#pragma once
// v40.0 Unified 360-Degree HD-UV Tri-Axial 3D Fish & Sea Turtle Engine + Per-Fish Micro Z-Buffer!
// Full 2x2 SWAR bilinear RGB565 body/shell + soft-AA 2x2 bilinear TexFin, continuous sub-pixel AA rims,
// HD 96x96/64x64/64x32 PSRAM atlases, glossy storybook eyes, fin-root contact AO & clean -90 deg rear tail!
// Runs in OPI PSRAM (~855 KB total, +0 B internal DRAM, < 6 KB Xtensa stack).

namespace fish3d {

static constexpr uint16_t f3Rgb(int r, int g, int b) {
    return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

static AQ_INLINE uint16_t lerp565Fast(uint16_t a, uint16_t b, unsigned t16) {
    if (t16 == 0u) return a;
    if (t16 >= 16u) return b;
    const uint32_t pa = packRgb565(a), pb = packRgb565(b);
    const uint32_t m = ((pa * (16u - t16) + pb * t16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
    return uint16_t(m | (m >> 16));
}

// Branchless SWAR 2x2 Bilinear RGB565 Filter (fu, fv in [0..16], 0 libm calls!)
static AQ_INLINE uint16_t bilerp565(uint16_t c00, uint16_t c10, uint16_t c01, uint16_t c11,
                                  unsigned fu, unsigned fv) {
    const uint32_t p00 = packRgb565(c00), p10 = packRgb565(c10);
    const uint32_t p01 = packRgb565(c01), p11 = packRgb565(c11);
    const unsigned iu = 16u - fu, iv = 16u - fv;
    const uint32_t top = ((p00 * iu + p10 * fu + 0x01004008u) >> 4) & 0x07E0F81Fu;
    const uint32_t bot = ((p01 * iu + p11 * fu + 0x01004008u) >> 4) & 0x07E0F81Fu;
    const uint32_t m   = ((top * iv + bot * fv + 0x01004008u) >> 4) & 0x07E0F81Fu;
    return uint16_t(m | (m >> 16));
}

enum class FrontFinKind : uint8_t {
    Normal = 0,     // Cozy rounded crest + classic tail
    VeilSilk,       // Flowing translucent Betta/Goldfish/Koi silk veil crest & tail halo
    GuppyMosaic,    // Shimmering rainbow mosaic fan tail billowing behind shoulders
    TallAngel,      // Majestic tall Angelfish dorsal & anal sails
    DiscusRim,      // Circular turquoise-coral rimmed dorsal/ventral arc
    LionSpikes,     // Dramatic radiating Lionfish spiky plumes
    BelugaNone,     // Smooth porcelain Beluga dome (no dorsal fin) + horizontal fluke
    PufferBall,     // Plump mochi Puffer (14 orbiting 3D spines when inflated!)
};

struct FrontSpec {
    bool enabled;       // True for all 16 bilateral fish & cetaceans
    float axBase;       // True 3D half-length (nose-to-tail torso X) at 1.0x scale
    float byBase;       // True 3D half-height (dorsal-to-ventral torso Y) at 1.0x scale
    float czBase;       // True 3D half-thickness (left-to-right plumpness Z) at 1.0x scale
    float rearTaper;    // Gentle organic rear-half vertical taper [0..0.32] toward caudal peduncle
    float boxyExp;      // 0 = smooth tri-axial ellipsoid, 1 = rounded superellipse cube (Yellow Boxfish!)
    float uBody0;       // Solid torso U start in sprite [0..1] (0..uBody0 is hand-drawn tail!)
    float uBody1;       // Solid torso U end in sprite [0..1]
    float vBody0;       // Solid torso core top V in sprite [0..1] (< vBody0 is dorsal fin!)
    float vBody1;       // Solid torso core bottom V in sprite [0..1] (> vBody1 is anal/ventral fin!)
    float eyeLx;        // 3D cheek eye local X in [-1..+1]
    float eyeLy;        // 3D cheek eye local Y in [-1..+1] (-up, +down)
    float eyeLz;        // 3D cheek eye lateral Z separation [0.54..0.66]
    float eyeR;         // Base chibi eye radius at 1.0x scale
    float pecLen;       // Paired 3D pectoral fin length (px at 1.0x)
    float pecH;         // Paired 3D pectoral fin half-width (px at 1.0x)
    float tailLenPx;    // Physical isotropic 3D tail length (px at 1.0x)
    FrontFinKind finKind;
    uint16_t finColA;   // Primary fin base RGB565
    uint16_t finColB;   // Secondary fin highlight/accent RGB565
    float hatLx;        // Per-species 3D forehead hat anchor local X
    float hatLy;        // Per-species 3D forehead hat anchor local Y (-up)
};

static constexpr FrontSpec FrontSpecs[TotalSpeciesCount] = {
    // 0: Goldfish — plump luminous tangerine calico body + big glossy eyes + plush flowing double butterfly fantail
    {true, 11.6f,  9.4f,  8.8f, 0.22f, 0.0f, 0.36f, 0.97f, 0.23f, 0.80f, 0.58f, -0.10f, 0.58f, 2.50f, 5.4f, 2.9f, 16.4f, FrontFinKind::VeilSilk,    f3Rgb(252, 126, 36), f3Rgb(255, 228, 152), 0.34f, -0.96f},
    // 1: Blue Tang — sleeker iconic oval + fuller sunny yellow pectorals
    {true, 15.0f,  8.6f,  6.8f, 0.26f, 0.0f, 0.23f, 0.97f, 0.14f, 0.92f, 0.63f, -0.12f, 0.60f, 2.35f, 6.6f, 3.4f, 10.4f, FrontFinKind::Normal,      f3Rgb(255, 218, 42), f3Rgb(255, 246, 148), 0.28f, -0.89f},
    // 2: Betta — orchid-lavender torpedo + mint-aqua pectorals + 3 lush cleanly-separated baroque magenta-turquoise silk curtains
    {true, 10.8f,  5.4f,  5.2f, 0.26f, 0.0f, 0.45f, 0.96f, 0.31f, 0.67f, 0.66f, -0.14f, 0.56f, 2.20f, 5.8f, 3.2f, 23.4f, FrontFinKind::VeilSilk,    f3Rgb(132, 232, 228), f3Rgb(220, 254, 250), 0.38f, -0.96f},
    // 3: Clownfish — plump glowing vermilion-orange + razor-crisp white bands + twin-lobed dorsal
    {true, 12.8f,  8.2f,  7.8f, 0.20f, 0.0f, 0.24f, 0.97f, 0.19f, 0.85f, 0.65f, -0.10f, 0.58f, 2.20f, 5.2f, 2.7f,  9.6f, FrontFinKind::Normal,      f3Rgb(250, 114, 42), f3Rgb(255, 210, 134), 0.34f, -0.96f},
    // 4: Pearl Gourami — sleek graceful horizontal rose-leaf oval + long hugging blankets + delicate pearls
    {true, 14.4f,  6.4f,  5.2f, 0.28f, 0.0f, 0.25f, 0.97f, 0.24f, 0.78f, 0.68f, -0.08f, 0.56f, 2.05f, 4.8f, 2.5f,  8.4f, FrontFinKind::VeilSilk,    f3Rgb(236, 152, 184), f3Rgb(255, 238, 242), 0.28f, -0.94f},
    // 5: Guppy — sleek sparkling turquoise-pearl torpedo + long sweeping silky flame-teardrop delta mosaic fan
    {true, 11.2f,  4.4f,  4.2f, 0.34f, 0.0f, 0.49f, 0.97f, 0.34f, 0.66f, 0.70f, -0.08f, 0.54f, 1.85f, 4.4f, 2.2f, 24.4f, FrontFinKind::GuppyMosaic, f3Rgb(255, 224, 152), f3Rgb(252, 134, 102), 0.46f, -0.96f},
    // 6: Congo Puffer — chubby lime ball + bigger cheerful eyes + plumper bubble-pink petal tufts
    {true, 10.0f,  9.6f,  9.4f, 0.04f, 0.0f, 0.28f, 0.94f, 0.14f, 0.88f, 0.58f, -0.16f, 0.60f, 2.65f, 4.6f, 2.7f,  7.4f, FrontFinKind::PufferBall,  f3Rgb(254, 148, 194), f3Rgb(255, 214, 232), 0.24f, -0.89f},
    // 7: Neon Tetra — bolder electric-cyan ribbon + sleek ruby tail wedge + crisp 90 deg eyes
    {true, 14.4f,  5.2f,  4.8f, 0.28f, 0.0f, 0.25f, 0.98f, 0.24f, 0.76f, 0.70f, -0.06f, 0.50f, 2.15f, 4.0f, 2.0f, 11.2f, FrontFinKind::Normal,      f3Rgb(204, 244, 255), f3Rgb(248, 254, 255), 0.46f, -0.96f},
    // 8: Angelfish — luminous cream-gold tiger diamond + soaring clean sails + sweeping lyre-tail
    {true, 10.4f,  9.2f,  4.8f, 0.16f, 0.0f, 0.26f, 0.96f, 0.26f, 0.72f, 0.62f, -0.08f, 0.55f, 2.05f, 4.6f, 2.4f, 11.4f, FrontFinKind::TallAngel,   f3Rgb(252, 228, 152), f3Rgb(146, 228, 228), 0.30f, -0.86f},
    // 9: Discus — true plump 1:1 circular pancake disc + concentric hugging crescent rims + 5 bold coral waves
    {true, 11.4f, 11.6f,  5.4f, 0.00f, 0.0f, 0.20f, 0.96f, 0.10f, 0.90f, 0.66f, -0.08f, 0.54f, 2.00f, 4.6f, 2.5f,  6.2f, FrontFinKind::DiscusRim,   f3Rgb(126, 236, 216), f3Rgb(32, 188, 204),  0.26f, -0.94f},
    // 10: Seahorse
    {false, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0, 0.0f, 0.0f},
    // 11: Lionfish — crisp negative-space candy-cane sunburst crown + closed 12-o'clock crest
    {true,  9.8f,  7.6f,  6.8f, 0.14f, 0.0f, 0.28f, 0.92f, 0.25f, 0.74f, 0.58f, -0.12f, 0.60f, 2.25f, 9.4f, 5.4f,  8.8f, FrontFinKind::LionSpikes,  f3Rgb(236, 86, 62),  f3Rgb(255, 240, 210), 0.36f, -0.92f},
    // 12: Golden Puffer — vibrant sunshine-gold ball + protruding 0 deg lips + front joyful D-smile
    {true, 10.0f,  9.6f,  9.4f, 0.04f, 0.0f, 0.28f, 0.94f, 0.14f, 0.88f, 0.58f, -0.14f, 0.60f, 2.45f, 4.6f, 2.7f,  7.6f, FrontFinKind::PufferBall,  f3Rgb(252, 168, 66), f3Rgb(255, 228, 136), 0.24f, -0.89f},
    // 13: Coral Puffer — cute calm coral-cream silhouette spikes + plush mint tail + rosy kissy lips
    {true,  9.8f,  9.5f,  9.3f, 0.04f, 0.0f, 0.28f, 0.94f, 0.14f, 0.88f, 0.58f, -0.12f, 0.60f, 2.30f, 4.6f, 2.7f,  7.8f, FrontFinKind::PufferBall,  f3Rgb(58, 200, 182), f3Rgb(176, 246, 236), 0.24f, -0.89f},
    // 14: Starlight Jellyfish
    {false, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0, 0.0f, 0.0f},
    // 15: Sakura Axolotl
    {false, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0, 0.0f, 0.0f},
    // 16: Coral Octopus
    {false, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0, 0.0f, 0.0f},
    // 17: Baby Sea Turtle
    {false, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0, 0.0f, 0.0f},
    // 18: Yellow Boxfish — plump puffed pillow-cube + true cube-bevel glossy eyes + Z-buffered morphing coral duck-lips
    {true, 10.6f,  9.6f,  9.2f, 0.00f, 1.0f, 0.26f, 0.90f, 0.14f, 0.88f, 0.68f, -0.14f, 0.68f, 2.60f, 4.6f, 2.8f,  7.8f, FrontFinKind::Normal,      f3Rgb(252, 166, 62), f3Rgb(255, 224, 132), 0.28f, -0.98f},
    // 19: Tancho Kohaku Koi — sleeker sinuous porcelain koi + lacquer crimson saddles + billowing double-lobe veil tail
    {true, 14.8f,  8.2f,  7.6f, 0.30f, 0.0f, 0.29f, 0.96f, 0.22f, 0.84f, 0.64f, -0.10f, 0.58f, 2.30f, 6.2f, 3.2f, 15.2f, FrontFinKind::VeilSilk,    f3Rgb(255, 248, 236), f3Rgb(255, 176, 138), 0.36f, -0.96f},
    // 20: Smiling Baby Beluga (+22% plump streamlined beluga.png hero: round melon forehead + soft blunt smile + plush flippers!)
    {true, 18.8f, 13.0f, 11.8f, 0.32f, 0.0f, 0.24f, 0.97f, 0.08f, 0.90f, 0.42f, 0.04f, 0.58f, 3.25f, 10.6f, 5.6f, 13.4f, FrontFinKind::BelugaNone,  f3Rgb(192, 228, 248), f3Rgb(255, 254, 246), 0.28f, -0.89f},
    // 21: Ice Leafy Seadragon
    {false, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0, 0.0f, 0.0f},
};

static inline float thickRatio(unsigned id, float puffAmt) {
    if (isPuffer(id)) return 0.78f + clampf(puffAmt, 0.0f, 1.0f) * 0.18f;
    switch (id) {
        case 14: return 0.90f;
        case 16: return 0.86f;
        case 15: return 0.82f;
        case 18: return 0.84f;
        case 20: return 0.82f;
        case 17: return 0.78f;
        case 10: return 0.76f;
        case 21: return 0.76f;
        case 0:  return 0.72f;
        case 3:  return 0.70f;
        case 9:  return 0.68f;
        case 11: return 0.68f;
        case 19: return 0.70f;
        case 1:  return 0.64f;
        case 4:  return 0.64f;
        case 8:  return 0.62f;
        default: return 0.62f;
    }
}

static inline bool isDarkOutline(uint16_t c) {
    return ((c >> 11) < 13u && ((c >> 5) & 63u) < 26u && (c & 31u) < 17u);
}

static inline int skinSlot(unsigned id) {
    static constexpr int8_t map[TotalSpeciesCount] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, -1, 10, 11, 12, -1, -1, -1, -1, 13, 14, 15, -1
    };
    return id < TotalSpeciesCount ? int(map[id]) : -1;
}

static float gNzLut[257];
static uint16_t gNzLutQ12[257];
static bool gNzLutReady = false;
static inline void ensureNzLut() {
    if (__builtin_expect(gNzLutReady, 1)) return;
    for (int i = 0; i <= 256; ++i) {
        const float r = std::min(0.996f, float(i) * (1.0f / 256.0f));
        const float v = sqrtf(std::max(0.001f, 1.0f - r));
        gNzLut[i] = v;
        gNzLutQ12[i] = static_cast<uint16_t>(v * 4096.0f + 0.5f);
    }
    gNzLutReady = true;
}

constexpr int SkinW = 96;
constexpr int SkinH = 96;
constexpr int SkinMipW = 48;
constexpr int SkinMipH = 48;
constexpr int TailW = 64;
constexpr int TailH = 64;
constexpr int TailMipW = 32;
constexpr int TailMipH = 32;
constexpr int FinW  = 64;
constexpr int FinH  = 32;
constexpr int FinMipW = 32;
constexpr int FinMipH = 16;
constexpr int ShellDim = 96;
constexpr int ShellMipDim = 48;
constexpr int ZBufMaxW = 104;
constexpr int ZBufMaxH = 84;
constexpr int SkinSlotCount = 16;

struct Fish3DKinematics {
    float swimEffort = 0.35f;
    float turnWhip = 0.0f;
    float finDrag = 0.0f;
    float stretchAmt = 0.0f;
    float sipRem = 0.0f;
    float napPose = 0.0f;
    bool sulky = false;
    bool isBaby = false;
};

struct TriVert3D {
    float sx, sy;     // Screen-space X, Y
    float u, v;       // Local parametric coordinates
    float nx, ny, nz; // World-space surface normal
    float ao;         // Smooth depth ambient occlusion [0..1]
    float wz;         // Exact world-space Z depth in pixels (for Micro Z-Buffer!)
};

struct QuadSortKey {
    uint8_t iu, iv;
    float z;
};

// HD OPI PSRAM Asset Cache + 2x2 Box-Filtered 1x Live-Tank Mipmaps + Off-Stack Mesh Scratch (~1.06 MB in 8 MB PSRAM, +0 B internal DRAM!)
struct BodySkinCache {
    uint16_t skin[SkinSlotCount][SkinW * SkinH];         // HD 96x96 spotless body skin (Guide >=1.15x)
    uint16_t skinMip[SkinSlotCount][SkinMipW * SkinMipH];// 48x48 box-filtered 1x live-tank mipmap (4.5 KB -> 4x less D-Cache traffic!)
    uint32_t tail[SkinSlotCount][TailW * TailH];         // HD 64x64 tail RGBA565A4 + bit20 ink + bits21..28 baked pleat
    uint32_t tailMip[SkinSlotCount][TailMipW * TailMipH];// 32x32 1x live-tank mipmap (4 KB!)
    uint32_t dorsal[SkinSlotCount][FinW * FinH];         // HD 64x32 dorsal fin RGBA565A4 + baked pleat
    uint32_t dorsalMip[SkinSlotCount][FinMipW * FinMipH];// 32x16 1x live-tank mipmap (2 KB!)
    uint32_t anal[SkinSlotCount][FinW * FinH];           // HD 64x32 anal/ventral fin RGBA565A4 + baked pleat
    uint32_t analMip[SkinSlotCount][FinMipW * FinMipH];  // 32x16 1x live-tank mipmap (2 KB!)
    float tailTopPx[SkinSlotCount];
    float tailBotPx[SkinSlotCount];
    float dorsHPx[SkinSlotCount];
    float analHPx[SkinSlotCount];
    float dorsUMin[SkinSlotCount];
    float dorsUMax[SkinSlotCount];
    float analUMin[SkinSlotCount];
    float analUMax[SkinSlotCount];
    bool hasDorsal[SkinSlotCount];
    bool hasAnal[SkinSlotCount];
    uint16_t turtleShell[ShellDim * ShellDim];           // Pre-baked HD emerald carapace dome
    int8_t turtleBevel[ShellDim * ShellDim];             // Pre-baked scute bevel relief
    uint16_t turtleShellMip[ShellMipDim * ShellMipDim];  // 48x48 1x live-tank turtle shell mipmap
    int8_t turtleBevelMip[ShellMipDim * ShellMipDim];    // 48x48 1x live-tank turtle bevel mipmap
    int16_t zBuf[ZBufMaxW * ZBufMaxH];                   // PSRAM fallback Micro Z-Buffer (17.5 KB) when external SRAM ZBuf released
    union {
        TriVert3D cone[2][8];
        TriVert3D cols[2][8];
        TriVert3D tailGrid[7][8];
        QuadSortKey qKeys[4 * 8];
        TriVert3D wingRows[3][5];
        TriVert3D hindRows[2][3];
        TriVert3D neckRing[2][8];
    } meshScratch;
    bool ready[SkinSlotCount];
    bool turtleReady;
};

static BodySkinCache *gSkinCache = nullptr;
static int16_t *gExternalZBuf = nullptr;

// Non-static external linkage so aquarium.ino can register/release the zero-wait 17.5 KB Internal SRAM Z-Buffer!
void setExternalZBuf(int16_t *buf) {
    gExternalZBuf = buf;
}

static inline int16_t *activeZBufPtr(BodySkinCache *cache) {
    return gExternalZBuf ? gExternalZBuf : (cache ? cache->zBuf : nullptr);
}

static BodySkinCache *getSkinCache() {
    if (__builtin_expect(gSkinCache != nullptr, 1)) return gSkinCache;
#ifdef ARDUINO
    gSkinCache = static_cast<BodySkinCache *>(heap_caps_calloc(1, sizeof(BodySkinCache), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!gSkinCache) gSkinCache = static_cast<BodySkinCache *>(calloc(1, sizeof(BodySkinCache)));
#else
    static BodySkinCache hostCache{};
    gSkinCache = &hostCache;
#endif
    return gSkinCache;
}

static AQ_INLINE int fastFloorI(float x) {
    const int i = static_cast<int>(x);
    return (x < static_cast<float>(i)) ? (i - 1) : i;
}

static AQ_INLINE int fastCeilI(float x) {
    const int i = static_cast<int>(x);
    return (x > static_cast<float>(i)) ? (i + 1) : i;
}

// Strict-aliasing / UBSan-clean fast inverse square root (~0.15% max error, ZERO callx8 sqrtf!)
static AQ_INLINE float invSqrtFast(float x) {
    uint32_t bits = 0;
    std::memcpy(&bits, &x, sizeof(bits));
    bits = 0x5f3759dfu - (bits >> 1);
    float y = 0.0f;
    std::memcpy(&y, &bits, sizeof(y));
    y *= (1.5f - 0.5f * x * y * y);
    return y;
}

// Single-cycle Xtensa LX7 hardware recip0.s + 2 NR iterations (full 24-bit IEEE precision in ~10 cycles vs ~65 cycles ROM __divsf3!)
static AQ_INLINE float fastRecip(float x) {
#if defined(ARDUINO) && defined(__XTENSA__)
    float r;
    __asm__("recip0.s %0, %1" : "=f"(r) : "f"(x));
    r = r * (2.0f - x * r);
    r = r * (2.0f - x * r);
    return r;
#else
    return 1.0f / x;
#endif
}

// 64-byte screen-space animated water-caustic crest LUT [0..15] (0 trig calls per pixel!)
static constexpr uint8_t kCausticLut[64] = {
    15, 14, 12,  9,  6,  4,  2,  1,  0,  0,  1,  2,  4,  6,  8, 10,
    11, 11, 10,  8,  6,  4,  2,  1,  0,  0,  1,  3,  6,  9, 12, 14,
    15, 14, 12,  9,  6,  3,  1,  0,  0,  1,  2,  4,  6,  8, 10, 11,
    11, 10,  8,  6,  4,  2,  1,  0,  0,  1,  2,  4,  6,  9, 12, 14,
};

// Per-Fish Tight Micro Z-Buffer: eliminates 100% of binary front/back hemisphere teleporting pops!
struct MicroZBuf {
    int16_t *data = nullptr;
    int ox = 0, oy = 0, w = 0, h = 0;

    inline void init(int16_t *buf, int cx, int cy, int halfW, int halfH) {
        data = buf;
        const int hw = std::min(ZBufMaxW / 2, std::max(16, halfW));
        const int hh = std::min(ZBufMaxH / 2, std::max(16, halfH));
        ox = cx - hw;
        oy = cy - hh;
        w = hw * 2;
        h = hh * 2;
        if (!data) return;
        // Fast 32-bit word clear (w is always even; int16_t(-32000) == 0x8300!)
        const int pairs = (w * h) >> 1;
        uint32_t *d32 = reinterpret_cast<uint32_t *>(data);
        constexpr uint32_t kClearPair = 0x83008300u;
        for (int i = 0; i < pairs; ++i) d32[i] = kClearPair;
    }

    AQ_INLINE bool test(int sx, int sy, int16_t zQ, int16_t bias = 0) const {
        if (!data) return true;
        const int lx = sx - ox, ly = sy - oy;
        if (unsigned(lx) >= unsigned(w) || unsigned(ly) >= unsigned(h)) return true;
        return (int(zQ) + int(bias) >= int(data[ly * w + lx]));
    }

    AQ_INLINE bool testAndWrite(int sx, int sy, int16_t zQ, int16_t bias = 0, bool writeZ = true) {
        if (!data) return true;
        const int lx = sx - ox, ly = sy - oy;
        if (unsigned(lx) >= unsigned(w) || unsigned(ly) >= unsigned(h)) return true;
        int16_t &cell = data[ly * w + lx];
        if (int(zQ) + int(bias) < int(cell)) return false;
        if (writeZ && zQ > cell) cell = zQ;
        return true;
    }

    AQ_INLINE void write(int sx, int sy, int16_t zQ) {
        if (!data) return;
        const int lx = sx - ox, ly = sy - oy;
        if (unsigned(lx) >= unsigned(w) || unsigned(ly) >= unsigned(h)) return;
        int16_t &cell = data[ly * w + lx];
        if (zQ > cell) cell = zQ;
    }
};

struct Shade3DCtx {
    float Lx, Ly, Lz;
    float Hx, Hy, Hz;
    uint32_t rimPack, specPack, shadePack, bouncePack, sssPack, fogPack, causticPack;
    uint32_t inkBotPack, inkTopPack;
    float keyGain, shadeGain, specGain, bounceGain, sssGain, causticGain;
    int causticPhaseI;
    unsigned fogA16;
    uint16_t fogCol;
    bool litOn;
};

static inline Shade3DCtx makeShade3DCtx(const FishLighting *lit,
                                        const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                        uint16_t rawInk = f3Rgb(39, 47, 78),
                                        float specBoostMul = 1.0f) {
    Shade3DCtx sc{};
    sc.litOn = (lit != nullptr && lit->enabled);
    const float nightAmt = sc.litOn ? lit->nightAmt : 0.0f;
    const float depthZ = sc.litOn ? lit->depthZ : 0.72f;
    const float rayLit = sc.litOn ? lit->rayLit : 0.25f;
    sc.fogA16 = sc.litOn ? static_cast<unsigned>(clampf((0.76f - depthZ) * 10.5f, 0.0f, 7.0f)) : 0u;
    sc.fogCol = sc.litOn ? lit->fogCol : f3Rgb(122, 184, 206);

    const float wLx = sc.litOn ? clampf(lit->lightDirX, -0.70f, 0.70f) : -0.35f;
    const float wLy = -0.84f, wLz = 0.46f;
    const float invL = invSqrtFast(wLx * wLx + wLy * wLy + wLz * wLz);
    sc.Lx = wLx * invL; sc.Ly = wLy * invL; sc.Lz = wLz * invL;
    const float hx = sc.Lx, hy = sc.Ly, hz = sc.Lz + 1.0f;
    const float invH = invSqrtFast(hx * hx + hy * hy + hz * hz);
    sc.Hx = hx * invH; sc.Hy = hy * invH; sc.Hz = hz * invH;

    const bool useClam = sc.litOn && (lit->clamGlow >= lit->sandBounce * 0.85f && lit->clamGlow > 0.05f);
    sc.bounceGain = sc.litOn ? clampf(useClam ? (lit->clamGlow * 1.15f) : (lit->sandBounce * 0.95f), 0.0f, 1.0f) : 0.0f;
    uint16_t inkC = applyTint(rawInk, rMap, gMap, bMap);
    // 4A Storybook Velvet: firm warm slate-navy top outline (56,74,104) with gentle aerial ink softening in deep water (z < 0.45)!
    const uint16_t slateInkTop = applyTint(nightAmt > 0.45f ? f3Rgb(68, 96, 134) : f3Rgb(56, 74, 104), rMap, gMap, bMap);
    uint16_t inkTopC = (sc.litOn && lit->inkRimCol)
                     ? lerp565Fast(slateInkTop, lit->inkRimCol, 5u)
                     : slateInkTop;
    if (sc.litOn && depthZ < 0.45f) {
        const unsigned inkSoftA = static_cast<unsigned>(clampf((0.45f - depthZ) * 14.0f, 0.0f, 5.0f));
        if (inkSoftA > 0u) {
            inkC = lerp565Fast(inkC, sc.fogCol, inkSoftA);
            inkTopC = lerp565Fast(inkTopC, sc.fogCol, inkSoftA);
        }
    }
    const float fadeG = sc.litOn ? clampf(lit->fadeGain, 0.0f, 1.0f) : 1.0f;
    const auto fadeRgb = [fadeG](uint16_t c) -> uint16_t {
        if (fadeG >= 0.99f) return c;
        const unsigned r = static_cast<unsigned>(float((c >> 11) & 31u) * fadeG + 0.5f);
        const unsigned g = static_cast<unsigned>(float((c >> 5) & 63u) * fadeG + 0.5f);
        const unsigned b = static_cast<unsigned>(float(c & 31u) * fadeG + 0.5f);
        return static_cast<uint16_t>((r << 11) | (g << 5) | b);
    };
    sc.rimPack = packRgb565(fadeRgb(sc.litOn ? (nightAmt > 0.45f ? f3Rgb(184, 236, 255) : lit->rimCol) : f3Rgb(242, 255, 246)));
    // Warm matte-velvet specular cream instead of cold harsh white enamel
    sc.specPack = packRgb565(fadeRgb(nightAmt > 0.45f ? f3Rgb(220, 244, 255) : f3Rgb(255, 250, 230)));
    sc.shadePack = packRgb565(sc.litOn ? lit->shadeCol : f3Rgb(38, 82, 114));
    sc.bouncePack = packRgb565(fadeRgb(sc.litOn ? (useClam ? lit->clamCol : lit->sandBounceCol) : f3Rgb(255, 240, 188)));
    sc.sssPack = packRgb565(fadeRgb(sc.litOn && lit->sssCol ? lit->sssCol
                            : (nightAmt > 0.45f ? f3Rgb(176, 224, 255) : f3Rgb(255, 242, 198))));
    sc.fogPack = packRgb565(sc.fogCol);
    const uint16_t causticBase = nightAmt > 0.45f ? f3Rgb(178, 234, 255)
                               : (sc.litOn ? lerp565Fast(f3Rgb(255, 252, 220), lit->rimCol, 6u) : f3Rgb(255, 252, 220));
    sc.causticPack = packRgb565(fadeRgb(causticBase));
    sc.inkBotPack = packRgb565(inkC);
    sc.inkTopPack = packRgb565(inkTopC);

    const float nearPunch = (0.84f + 0.34f * depthZ) * (1.0f - float(sc.fogA16) * 0.045f);
    sc.keyGain = (0.86f + rayLit * 0.36f) * nearPunch * fadeG;
    sc.shadeGain = (0.94f + depthZ * 0.20f) * nearPunch;
    sc.specGain = (0.68f + rayLit * 0.24f) * nearPunch * specBoostMul * fadeG;
    sc.sssGain = (0.72f + rayLit * 0.35f) * (1.0f - nightAmt * 0.45f) * (1.0f - float(sc.fogA16) * 0.06f) * fadeG;
    sc.bounceGain *= fadeG;
    const float depthCaust = (depthZ > 0.72f)
        ? (1.0f + clampf((depthZ - 0.72f) * (0.18f / 0.28f), 0.0f, 0.18f))
        : ((depthZ < 0.34f) ? clampf(0.60f + depthZ * (0.40f / 0.34f), 0.55f, 1.0f) : 1.0f);
    sc.causticGain = sc.litOn
        ? clampf((0.28f + rayLit * 0.72f) * (1.0f - nightAmt * 0.74f) * (1.0f - float(sc.fogA16) * 0.06f) * depthCaust, 0.0f, 1.0f) * fadeG
        : 0.0f;
    sc.causticPhaseI = sc.litOn ? int(lit->causticPhase * 10.0f) : 0;
    return sc;
}

// Unified Non-Template Shader Descriptor for Single I-Cache-Friendly rasterTri3D (~6 KB vs 40.4 KB!)
enum class TriShaderKind : uint8_t {
    TexFin = 0,   // Sampled tail/dorsal/anal RGBA565A4 + pre-baked pleat normal (bits 21..28)
    Peduncle,     // Smooth top-to-bottom lerp (caudal peduncle / turtle neck)
    BelugaFluke,  // Double-sided pillowy Beluga twin heart-fluke
    Pectoral,     // Paired 3D pectoral fan / Beluga paddle flipper
    TurtleWing,   // Spotted emerald/cream sea-turtle scythe wing blade
    TurtleHind,   // Spotted sea-turtle hind hydrofoil rudder
    TurtleTail,   // Cute pointed sea-turtle tail
    Solid,        // Simple two-tone solid (helper for Phase 2 special 3D primitives!)
    OctoArm,      // Fast 1x IRAM #16 Coral Octopus articulated arm with cream suckers
    JellyTent,    // Fast 1x Zero-IRAM #14 Starlight Jellyfish oral curtains & marginal ribbons
    AxoGill,      // Fast 1x Zero-IRAM #15 Sakura Axolotl feathery gill plumes
    AxoLeg,       // Fast 1x Zero-IRAM #15 Sakura Axolotl stubby 3-toed legs
    AxoTail,      // Fast 1x Zero-IRAM #15 Sakura Axolotl ruffled translucent tail
    SeahorsePart, // Fast 1x Zero-IRAM #10 Mint Seahorse spiral tail / scalloped crest & fan
    SeadragonPart,// Fast 1x Zero-IRAM #21 Ice Seadragon spiral tail / scalloped leaf fronds
    Custom,       // Extensible callback hook for bespoke HD showcase shaders
};

struct TriPixelOut {
    uint16_t col;
    uint8_t alpha16;
    uint8_t outlineA;
    float specMul;
    float sssAmt;
    float pleatN;
};

using TriCustomPixelFn = bool (*)(const void *ctx, float u, float v, bool backFace, TriPixelOut &out);

struct TriShaderParams {
    TriShaderKind kind = TriShaderKind::Solid;
    const uint32_t *tex = nullptr;
    int texW = 0, texH = 0;
    const uint8_t *rMap = nullptr;
    const uint8_t *gMap = nullptr;
    const uint8_t *bMap = nullptr;
    uint16_t colA = 0, colB = 0, colC = 0, colD = 0, colE = 0, colF = 0;
    float specMul = 0.70f;
    float sssBase = 0.28f;
    float sssSlope = 0.62f;
    float pleatGain = 0.0f;
    uint8_t flags = 0;      // Bit0=isSoftSilk, Bit1=isBeluga, Bit2=useVForSss, Bit3=boldOutline, Bit4=neckBand, Bit5=fastLiveTex (1-tap on 64x64/64x32 in 1x tank)
    uint8_t maxOutlineA = 14u;
    TriCustomPixelFn customFn = nullptr;
    const void *customCtx = nullptr;
};

// Pre-collapsed 1-blend affine triangle lighting: composes SSS + Key/Spec + Shade + Bounce + Sil + Fog
// mathematically ONCE per triangle into s_out = ((s * keepW + biasPack) >> 4) & 0x07E0F81Fu (5 cycles/px vs 45!)
struct CollapsedTriLight {
    uint32_t keepW;
    uint32_t biasPack;
};

static AQ_IRAM __attribute__((noinline)) CollapsedTriLight collapseLightBlend(
    const Shade3DCtx &sc,
    unsigned sssA, unsigned keyA, unsigned shadeA,
    unsigned bounceA, unsigned silA, uint32_t silPack) {
    // Pure-integer Q12 composition (identical to float blend, ~25 cycles, 0 floats, ~180 B IRAM)
    uint32_t keep = 4096u;
    uint32_t addR = 0u, addG = 0u, addB = 0u;
    auto mixIn = [&](uint32_t pack, unsigned a16) {
        if (a16 == 0u) return;
        const uint32_t inv = 16u - a16;
        const uint32_t w = a16 << 8;
        keep = (keep * inv + 8u) >> 4;
        addR = ((addR * inv + 8u) >> 4) + ((pack >> 11) & 31u) * w;
        addG = ((addG * inv + 8u) >> 4) + ((pack >> 21) & 63u) * w;
        addB = ((addB * inv + 8u) >> 4) + (pack & 31u) * w;
    };
    mixIn(sc.sssPack, sssA);
    mixIn(sc.rimPack, keyA);
    mixIn(sc.shadePack, shadeA);
    mixIn(sc.bouncePack, bounceA);
    mixIn(silPack, silA);
    mixIn(sc.fogPack, sc.fogA16);
    const uint32_t keepW = std::min(uint32_t(16u), (keep + 128u) >> 8);
    const uint32_t maxR = (16u - keepW) * 31u;
    const uint32_t maxG = (16u - keepW) * 63u;
    const uint32_t rQ4 = std::min(maxR, (addR + 128u) >> 8);
    const uint32_t gQ4 = std::min(maxG, (addG + 128u) >> 8);
    const uint32_t bQ4 = std::min(maxR, (addB + 128u) >> 8);
    const uint32_t bias = ((gQ4 + 8u) << 21) | ((rQ4 + 8u) << 11) | (bQ4 + 8u);
    return {keepW, bias};
}

static AQ_IRAM __attribute__((noinline)) void computeTriLightBase(const TriVert3D &v0, const TriVert3D &v1, const TriVert3D &v2,
                                       const Shade3DCtx &sc, const TriShaderParams &sh, float silInkThresh,
                                       bool &backFaceOut, unsigned &sssA, unsigned &keyA, unsigned &shadeA,
                                       unsigned &bounceA, unsigned &silA, uint32_t &inkPackOut, uint16_t &inkColOut) {
    float fnx = (v0.nx + v1.nx + v2.nx) * (1.0f / 3.0f);
    float fny = (v0.ny + v1.ny + v2.ny) * (1.0f / 3.0f);
    float fnz = (v0.nz + v1.nz + v2.nz) * (1.0f / 3.0f);
    backFaceOut = (fnz < 0.0f);
    const float fnL2 = fnx * fnx + fny * fny + fnz * fnz;
    if (fnL2 > 1e-4f) { const float iN = invSqrtFast(fnL2); fnx *= iN; fny *= iN; fnz *= iN; }
    else { fnx = 0.0f; fny = -0.25f; fnz = 0.968f; }
    if (fnz < 0.0f) { fnx = -fnx; fny = -fny; fnz = -fnz; }

    const float aoAvg = clampf((v0.ao + v1.ao + v2.ao) * (1.0f / 3.0f), 0.0f, 1.0f);
    const bool isSilk = (sh.flags & 1u) != 0u;
    const float sssT = (sh.flags & 4u)
        ? ((v0.v + v1.v + v2.v) * (1.0f / 3.0f))
        : ((v0.u + v1.u + v2.u) * (1.0f / 3.0f));
    const float sssAmt = (sh.kind == TriShaderKind::Pectoral) ? (isSilk ? (backFaceOut ? 0.42f : 0.32f) : 0.28f)
                       : (sh.kind == TriShaderKind::TexFin)   ? clampf(sh.sssBase + sssT * sh.sssSlope, 0.0f, 0.94f)
                       : sh.sssBase;
    const float ndotl = fnx * sc.Lx + fny * sc.Ly + fnz * sc.Lz - aoAvg * 0.36f;
    const float fres = (fny < 0.34f) ? ((1.0f - fnz) * (1.0f - fnz) * clampf(0.58f - fny * 0.65f, 0.0f, 0.95f) * 0.76f) : 0.0f;

    sssA = 0u;
    if (sssAmt > 0.02f && sc.sssGain > 0.05f && (ndotl > -0.28f || backFaceOut)) {
        sssA = std::min(5u, static_cast<unsigned>(sssAmt * sc.sssGain * 4.4f * (backFaceOut ? 1.08f : 1.0f) + 0.5f));
    }
    keyA = 0u; shadeA = 0u;
    if (ndotl > 0.10f) {
        keyA = std::min(6u, static_cast<unsigned>(clampf((ndotl - 0.10f) * sc.keyGain * 0.72f + fres * 0.76f, 0.0f, 1.0f) * 6.4f + 0.5f));
    } else {
        const bool silkBack = backFaceOut && isSilk && sssAmt > 0.38f;
        const unsigned maxShade = silkBack ? 4u : ((backFaceOut && sssAmt > 0.32f) ? 5u : ((sssAmt > 0.30f) ? 6u : 8u));
        const float shadeAtt = silkBack ? 0.40f : ((backFaceOut && sssAmt > 0.32f) ? 0.54f : (sssAmt > 0.30f ? 0.64f : 0.84f));
        shadeA = std::min(maxShade, static_cast<unsigned>(clampf((0.10f - ndotl) * sc.shadeGain * shadeAtt + aoAvg * 0.26f, 0.0f, 0.90f) * float(maxShade) + 0.5f));
        if (fres > 0.10f && fny < 0.14f) keyA = std::min(5u, static_cast<unsigned>(fres * 5.4f + 0.5f));
    }
    if (sh.specMul > 0.05f && fny < 0.32f && ndotl > 0.05f) {
        const float ndoth = fnx * sc.Hx + fny * sc.Hy + fnz * sc.Hz;
        if (ndoth > 0.72f) {
            const float sp2 = ndoth * ndoth, sp4 = sp2 * sp2, sp8 = sp4 * sp4;
            const unsigned ga = std::min(5u, static_cast<unsigned>(clampf(sp8 * 1.30f * sc.specGain * sh.specMul, 0.0f, 1.0f) * 5.0f + 0.5f));
            keyA = std::min(7u, keyA + ga);
        }
    }
    bounceA = 0u;
    if (fny > 0.18f && (sc.bounceGain > 0.02f || (backFaceOut && sssAmt > 0.32f))) {
        const float effB = std::max(sc.bounceGain, (backFaceOut && sssAmt > 0.32f) ? 0.44f : 0.0f);
        bounceA = std::min(5u, static_cast<unsigned>((fny - 0.18f) * 1.35f * effB * 5.2f + 0.5f));
    }
    silA = 0u;
    if (silInkThresh > 0.0f && fnz < silInkThresh) {
        const float edgeT = (silInkThresh - fnz) * fastRecip(silInkThresh);
        silA = std::min(14u, static_cast<unsigned>(edgeT * edgeT * 15.0f + 0.5f));
    }
    inkPackOut = (fny < -0.45f) ? sc.inkTopPack : sc.inkBotPack;
    const uint32_t inkFog = (sc.fogA16 > 0u)
        ? (((inkPackOut * (16u - sc.fogA16) + sc.fogPack * sc.fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu)
        : inkPackOut;
    inkColOut = uint16_t(inkFog | (inkFog >> 16));
}

// 1. ZERO-FLOAT, ZERO-MEMCPY Internal IRAM Rasterizer for 1x Live-Tank TexFin (80% of all fish triangles: tail/dorsal/anal!)
// Pure Q8 integer edge stepping + Q12 UV + Q8 Z (unsigned mod-2^32 stepping: 0 signed overflow UB) + 1-blend collapsed lighting
static AQ_IRAM __attribute__((noinline))
void rasterTri3DFastTexFin(uint16_t *p, const TriVert3D &aIn, const TriVert3D &bIn, const TriVert3D &cIn,
                           const Shade3DCtx &sc, const TriShaderParams &sh,
                           MicroZBuf *zBuf, bool writeZ, int16_t zBias) {
    if (!sh.tex) return;
    const TriVert3D *pv0 = &aIn, *pv1 = &bIn, *pv2 = &cIn;
    float area = (pv1->sx - pv0->sx) * (pv2->sy - pv0->sy) - (pv1->sy - pv0->sy) * (pv2->sx - pv0->sx);
    if (fabsf(area) < 0.04f) return;
    if (area < 0.0f) { std::swap(pv1, pv2); area = -area; }
    const TriVert3D &v0 = *pv0, &v1 = *pv1, &v2 = *pv2;
    const int minX = std::max(0, fastFloorI(std::min(v0.sx, std::min(v1.sx, v2.sx))));
    const int maxX = std::min(W - 1, fastCeilI(std::max(v0.sx, std::max(v1.sx, v2.sx))));
    const int minY = std::max(26, fastFloorI(std::min(v0.sy, std::min(v1.sy, v2.sy))));
    const int maxY = std::min(H - 1, fastCeilI(std::max(v0.sy, std::max(v1.sy, v2.sy))));
    if (minX > maxX || minY > maxY) return;

    const float invArea = fastRecip(area);
    const auto isTopLeft = [](const TriVert3D &p0, const TriVert3D &p1) -> bool {
        return (p1.sy < p0.sy) || (p1.sy == p0.sy && p1.sx > p0.sx);
    };
    const float dx12 = v2.sx - v1.sx, dy12 = v2.sy - v1.sy;
    const float dx20 = v0.sx - v2.sx, dy20 = v0.sy - v2.sy;
    const float dx01 = v1.sx - v0.sx, dy01 = v1.sy - v0.sy;
    const float d0x = -dy12 * invArea, d1x = -dy20 * invArea, d2x = -dy01 * invArea;
    const float d0y =  dx12 * invArea, d1y =  dx20 * invArea, d2y =  dx01 * invArea;
    const float fx0 = float(minX) + 0.5f, fy0 = float(minY) + 0.5f;
    const float e0F = dx12 * (fy0 - v1.sy) - dy12 * (fx0 - v1.sx);
    const float e1F = dx20 * (fy0 - v2.sy) - dy20 * (fx0 - v2.sx);
    const float e2F = dx01 * (fy0 - v0.sy) - dy01 * (fx0 - v0.sx);
    const float w0I = e0F * invArea, w1I = e1F * invArea, w2I = 1.0f - w0I - w1I;

    // Q8 fixed-point edges (sub-pixel accurate, single `(e0|e1|e2)>=0` inside test!)
    int32_t e0Row = int32_t(e0F * 256.0f) + (isTopLeft(v1, v2) ? 0 : 1);
    int32_t e1Row = int32_t(e1F * 256.0f) + (isTopLeft(v2, v0) ? 0 : 1);
    int32_t e2Row = int32_t(e2F * 256.0f) + (isTopLeft(v0, v1) ? 0 : 1);
    const int32_t dE0X = -int32_t(dy12 * 256.0f), dE1X = -int32_t(dy20 * 256.0f), dE2X = -int32_t(dy01 * 256.0f);
    const int32_t dE0Y =  int32_t(dx12 * 256.0f), dE1Y =  int32_t(dx20 * 256.0f), dE2Y =  int32_t(dx01 * 256.0f);

    const float uSc = float(sh.texW) * 4096.0f;
    const float vSc = float(sh.texH) * 4096.0f;
    constexpr float zSc = 64.0f * 256.0f;
    const float u0F    = (v0.u  * w0I + v1.u  * w1I + v2.u  * w2I) * uSc;
    const float v0F    = (v0.v  * w0I + v1.v  * w1I + v2.v  * w2I) * vSc;
    const float duDxF  = (v0.u  * d0x + v1.u  * d1x + v2.u  * d2x) * uSc;
    const float duDyF  = (v0.u  * d0y + v1.u  * d1y + v2.u  * d2y) * uSc;
    const float dvDxF  = (v0.v  * d0x + v1.v  * d1x + v2.v  * d2x) * vSc;
    const float dvDyF  = (v0.v  * d0y + v1.v  * d1y + v2.v  * d2y) * vSc;
    const float wz0F   = (v0.wz * w0I + v1.wz * w1I + v2.wz * w2I) * zSc;
    const float dwzDxF = (v0.wz * d0x + v1.wz * d1x + v2.wz * d2x) * zSc;
    const float dwzDyF = (v0.wz * d0y + v1.wz * d1y + v2.wz * d2y) * zSc;
    if (fabsf(u0F) > 1.0e9f || fabsf(v0F) > 1.0e9f || fabsf(wz0F) > 1.0e9f ||
        fabsf(duDxF) > 2.0e8f || fabsf(duDyF) > 2.0e8f ||
        fabsf(dvDxF) > 2.0e8f || fabsf(dvDyF) > 2.0e8f ||
        fabsf(dwzDxF) > 2.0e8f || fabsf(dwzDyF) > 2.0e8f) return;
    uint32_t uRow  = static_cast<uint32_t>(static_cast<int32_t>(u0F));
    uint32_t vRow  = static_cast<uint32_t>(static_cast<int32_t>(v0F));
    uint32_t wzRow = static_cast<uint32_t>(static_cast<int32_t>(wz0F));
    const uint32_t duDx  = static_cast<uint32_t>(static_cast<int32_t>(duDxF));
    const uint32_t duDy  = static_cast<uint32_t>(static_cast<int32_t>(duDyF));
    const uint32_t dvDx  = static_cast<uint32_t>(static_cast<int32_t>(dvDxF));
    const uint32_t dvDy  = static_cast<uint32_t>(static_cast<int32_t>(dvDyF));
    const uint32_t dwzDx = static_cast<uint32_t>(static_cast<int32_t>(dwzDxF));
    const uint32_t dwzDy = static_cast<uint32_t>(static_cast<int32_t>(dwzDyF));

    bool backFace = false;
    unsigned sssA = 0u, keyA = 0u, shadeA = 0u, bounceA = 0u, silA = 0u;
    uint32_t inkPack = 0u; uint16_t triInkOut = 0u;
    computeTriLightBase(v0, v1, v2, sc, sh, 0.0f, backFace, sssA, keyA, shadeA, bounceA, silA, inkPack, triInkOut);
    CollapsedTriLight cl[3];
    cl[1] = collapseLightBlend(sc, sssA, keyA, shadeA, bounceA, 0u, 0u);
    const bool hasPleat = (sh.pleatGain > 0.01f);
    if (hasPleat) {
        cl[0] = collapseLightBlend(sc, sssA, keyA, std::min(8u, shadeA + 1u), bounceA, 0u, 0u);
        cl[2] = collapseLightBlend(sc, sssA, std::min(7u, keyA + 1u), shadeA, bounceA, 0u, 0u);
    } else {
        cl[0] = cl[2] = cl[1];
    }

    const uint32_t *const tex = sh.tex;
    const uint8_t *const rMap = sh.rMap, *const gMap = sh.gMap, *const bMap = sh.bMap;
    const int texW = sh.texW, texH = sh.texH;
    const unsigned maxOutA = sh.maxOutlineA;
    const bool isSilk = (sh.flags & 1u) != 0u;
    const int zOx = (zBuf && zBuf->data) ? zBuf->ox : 0;
    const int zOy = (zBuf && zBuf->data) ? zBuf->oy : 0;
    const int zW  = (zBuf && zBuf->data) ? zBuf->w  : 0;
    const int zH  = (zBuf && zBuf->data) ? zBuf->h  : 0;
    int16_t *const zData = (zBuf && zBuf->data) ? zBuf->data : nullptr;

    for (int py = minY; py <= maxY; ++py) {
        uint16_t *dstRow = p + py * W;
        const int zLy = py - zOy;
        int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
        int32_t e0 = e0Row, e1 = e1Row, e2 = e2Row;
        uint32_t u = uRow, v = vRow, wz = wzRow;
        bool entered = false;
        for (int px = minX; px <= maxX; ++px) {
            if ((e0 | e1 | e2) >= 0) {
                entered = true;
                const int16_t zQ = static_cast<int16_t>(static_cast<int32_t>(wz) >> 8);
                const bool zInX = (zRow != nullptr && unsigned(px - zOx) < unsigned(zW));
                if (!zInX || (int(zQ) + int(zBias) >= int(zRow[px]))) {
                    const unsigned tx0 = static_cast<unsigned>(static_cast<int32_t>(u) >> 12);
                    const unsigned ty0 = static_cast<unsigned>(static_cast<int32_t>(v) >> 12);
                    if (tx0 < unsigned(texW) && ty0 < unsigned(texH)) {
                        const uint32_t t00 = tex[ty0 * texW + tx0];
                        const unsigned rawA = (t00 >> 16) & 15u;
                        if (rawA >= 2u) {
                            if ((t00 & (1u << 20)) && maxOutA > 0u) {
                                const unsigned a = std::min(maxOutA, rawA + 1u);
                                if (zInX && writeZ && a >= 8u && zQ > zRow[px]) zRow[px] = zQ;
                                if (a >= 16u) dstRow[px] = triInkOut;
                                else blendPixel(dstRow[px], triInkOut, a);
                            } else {
                                uint16_t c = uint16_t(t00);
                                if (rMap) c = uint16_t((rMap[(c >> 11) & 31u] << 11) | (gMap[(c >> 5) & 63u] << 5) | bMap[c & 31u]);
                                const unsigned a = isSilk ? std::min(14u, rawA) : std::min(16u, rawA + 1u);
                                if (zInX && writeZ && a >= 8u && zQ > zRow[px]) zRow[px] = zQ;
                                const unsigned pi = hasPleat ? (((t00 >> 21) & 0xFFu) < 112u ? 0u : ((((t00 >> 21) & 0xFFu) > 144u) ? 2u : 1u)) : 1u;
                                const uint32_t s = ((packRgb565(c) * cl[pi].keepW + cl[pi].biasPack) >> 4) & 0x07E0F81Fu;
                                const uint16_t outCol = uint16_t(s | (s >> 16));
                                if (a >= 16u) dstRow[px] = outCol;
                                else blendPixel(dstRow[px], outCol, a);
                            }
                        }
                    }
                }
            } else if (entered) {
                break;
            }
            e0 += dE0X; e1 += dE1X; e2 += dE2X;
            u += duDx; v += dvDx; wz += dwzDx;
        }
        e0Row += dE0Y; e1Row += dE1Y; e2Row += dE2Y;
        uRow += duDy; vRow += dvDy; wzRow += dwzDy;
    }
}

// 2. LEAN Internal IRAM Rasterizer for 1x Live-Tank Geometry: Peduncle, Pectoral, Solid & OctoArm (~1.4 KB IRAM!)
// Q8 integer edge + Q8 Z (unsigned mod-2^32 stepping) + 1-blend collapsed lighting
static AQ_IRAM __attribute__((noinline))
void rasterTri3DFastGeom(uint16_t *p, const TriVert3D &aIn, const TriVert3D &bIn, const TriVert3D &cIn,
                         const Shade3DCtx &sc, const TriShaderParams &sh,
                         MicroZBuf *zBuf, bool writeZ, int16_t zBias, float silInkThresh) {
    const TriVert3D *pv0 = &aIn, *pv1 = &bIn, *pv2 = &cIn;
    float area = (pv1->sx - pv0->sx) * (pv2->sy - pv0->sy) - (pv1->sy - pv0->sy) * (pv2->sx - pv0->sx);
    if (fabsf(area) < 0.04f) return;
    if (area < 0.0f) { std::swap(pv1, pv2); area = -area; }
    const TriVert3D &v0 = *pv0, &v1 = *pv1, &v2 = *pv2;
    const int minX = std::max(0, fastFloorI(std::min(v0.sx, std::min(v1.sx, v2.sx))));
    const int maxX = std::min(W - 1, fastCeilI(std::max(v0.sx, std::max(v1.sx, v2.sx))));
    const int minY = std::max(26, fastFloorI(std::min(v0.sy, std::min(v1.sy, v2.sy))));
    const int maxY = std::min(H - 1, fastCeilI(std::max(v0.sy, std::max(v1.sy, v2.sy))));
    if (minX > maxX || minY > maxY) return;

    const float invArea = fastRecip(area);
    const auto isTopLeft = [](const TriVert3D &p0, const TriVert3D &p1) -> bool {
        return (p1.sy < p0.sy) || (p1.sy == p0.sy && p1.sx > p0.sx);
    };
    const float dx12 = v2.sx - v1.sx, dy12 = v2.sy - v1.sy;
    const float dx20 = v0.sx - v2.sx, dy20 = v0.sy - v2.sy;
    const float dx01 = v1.sx - v0.sx, dy01 = v1.sy - v0.sy;
    const float d0x = -dy12 * invArea, d1x = -dy20 * invArea, d2x = -dy01 * invArea;
    const float d0y =  dx12 * invArea, d1y =  dx20 * invArea, d2y =  dx01 * invArea;
    const float fx0 = float(minX) + 0.5f, fy0 = float(minY) + 0.5f;
    const float e0F = dx12 * (fy0 - v1.sy) - dy12 * (fx0 - v1.sx);
    const float e1F = dx20 * (fy0 - v2.sy) - dy20 * (fx0 - v2.sx);
    const float e2F = dx01 * (fy0 - v0.sy) - dy01 * (fx0 - v0.sx);
    const float w0I = e0F * invArea, w1I = e1F * invArea, w2I = 1.0f - w0I - w1I;

    int32_t e0Row = int32_t(e0F * 256.0f) + (isTopLeft(v1, v2) ? 0 : 1);
    int32_t e1Row = int32_t(e1F * 256.0f) + (isTopLeft(v2, v0) ? 0 : 1);
    int32_t e2Row = int32_t(e2F * 256.0f) + (isTopLeft(v0, v1) ? 0 : 1);
    const int32_t dE0X = -int32_t(dy12 * 256.0f), dE1X = -int32_t(dy20 * 256.0f), dE2X = -int32_t(dy01 * 256.0f);
    const int32_t dE0Y =  int32_t(dx12 * 256.0f), dE1Y =  int32_t(dx20 * 256.0f), dE2Y =  int32_t(dx01 * 256.0f);

    float uRow = v0.u * w0I + v1.u * w1I + v2.u * w2I;
    float vRow = v0.v * w0I + v1.v * w1I + v2.v * w2I;
    const float duDx = v0.u * d0x + v1.u * d1x + v2.u * d2x;
    const float duDy = v0.u * d0y + v1.u * d1y + v2.u * d2y;
    const float dvDx = v0.v * d0x + v1.v * d1x + v2.v * d2x;
    const float dvDy = v0.v * d0y + v1.v * d1y + v2.v * d2y;
    constexpr float zSc = 64.0f * 256.0f;
    const float wz0F   = (v0.wz * w0I + v1.wz * w1I + v2.wz * w2I) * zSc;
    const float dwzDxF = (v0.wz * d0x + v1.wz * d1x + v2.wz * d2x) * zSc;
    const float dwzDyF = (v0.wz * d0y + v1.wz * d1y + v2.wz * d2y) * zSc;
    if (fabsf(wz0F) > 1.0e9f || fabsf(dwzDxF) > 2.0e8f || fabsf(dwzDyF) > 2.0e8f) return;
    uint32_t wzRow = static_cast<uint32_t>(static_cast<int32_t>(wz0F));
    const uint32_t dwzDx = static_cast<uint32_t>(static_cast<int32_t>(dwzDxF));
    const uint32_t dwzDy = static_cast<uint32_t>(static_cast<int32_t>(dwzDyF));

    bool backFace = false;
    unsigned sssA = 0u, keyA = 0u, shadeA = 0u, bounceA = 0u, silA = 0u;
    uint32_t inkPack = 0u; uint16_t triInkOut = 0u;
    computeTriLightBase(v0, v1, v2, sc, sh, silInkThresh, backFace, sssA, keyA, shadeA, bounceA, silA, inkPack, triInkOut);
    const CollapsedTriLight cl = collapseLightBlend(sc, sssA, keyA, shadeA, bounceA, silA, inkPack);

    const TriShaderKind kind = sh.kind;
    const bool isSilk = (sh.flags & 1u) != 0u;
    const int zOx = (zBuf && zBuf->data) ? zBuf->ox : 0;
    const int zOy = (zBuf && zBuf->data) ? zBuf->oy : 0;
    const int zW  = (zBuf && zBuf->data) ? zBuf->w  : 0;
    const int zH  = (zBuf && zBuf->data) ? zBuf->h  : 0;
    int16_t *const zData = (zBuf && zBuf->data) ? zBuf->data : nullptr;

    for (int py = minY; py <= maxY; ++py) {
        uint16_t *dstRow = p + py * W;
        const int zLy = py - zOy;
        int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
        int32_t e0 = e0Row, e1 = e1Row, e2 = e2Row;
        uint32_t wz = wzRow;
        float u = uRow, v = vRow;
        bool entered = false;
        for (int px = minX; px <= maxX; ++px) {
            if ((e0 | e1 | e2) >= 0) {
                entered = true;
                const int16_t zQ = static_cast<int16_t>(static_cast<int32_t>(wz) >> 8);
                const bool zInX = (zRow != nullptr && unsigned(px - zOx) < unsigned(zW));
                if (!zInX || (int(zQ) + int(zBias) >= int(zRow[px]))) {
                    uint16_t baseCol = 0;
                    unsigned alpha16 = 16u, outlineA = 0u;
                    bool keep = false;
                    if (kind == TriShaderKind::Pectoral) {
                        if (sh.flags & 32u) {
                            // 3 broad plush candy-cane Lionfish pectoral fan feathers with soft cream tips
                            const float av = fabsf(v);
                            const float rayF = (v + 1.0f) * 1.5f;
                            const int rayIdx = std::min(2, std::max(0, int(rayF)));
                            const float rayLocal = fabsf((rayF - float(rayIdx)) - 0.5f) * 2.0f;
                            const float maxU = 1.0f - 0.16f * av * av;
                            const float webLim = maxU * (0.58f + 0.16f * (1.0f - rayLocal));
                            const bool inSpine = (rayLocal < (0.64f + 0.10f * (1.0f - u))) && (u <= maxU);
                            const bool inBulb = (rayLocal < 0.68f) && (u > maxU - 0.18f) && (u <= maxU + 0.02f);
                            const bool inWeb = (u <= webLim) && (av < 0.95f);
                            if (inSpine || inBulb || inWeb) {
                                if (inBulb) {
                                    if (rayLocal > 0.56f || u > maxU - 0.045f) { outlineA = 9u; alpha16 = 9u; }
                                    else baseCol = sh.colB;
                                } else if (inSpine) {
                                    if (u > webLim && rayLocal > 0.55f) { outlineA = 8u; alpha16 = 8u; }
                                    else baseCol = (int(u * 3.2f + float(rayIdx & 1) * 0.45f) & 1) ? sh.colB : sh.colA;
                                } else { alpha16 = 11u; baseCol = sh.colC; }
                                keep = true;
                            }
                        } else {
                            const bool isBelugaP = (sh.flags & 2u) != 0u;
                            const float tipU = isBelugaP ? (u > 0.48f ? ((u - 0.48f) * (1.0f / 0.52f)) : 0.0f)
                                                         : (u > 0.52f ? ((u - 0.52f) * (1.0f / 0.48f)) : 0.0f);
                            const float edgeR = v * v + tipU * tipU;
                            if (edgeR <= (isBelugaP ? 1.02f : 1.04f)) {
                                alpha16 = isBelugaP ? 16u : (isSilk ? 12u : 15u);
                                if (u > (isBelugaP ? 0.08f : 0.14f) && (edgeR > 0.76f || fabsf(v) > (isBelugaP ? 0.84f : 0.82f))) {
                                    if (isBelugaP) { baseCol = sh.colC; alpha16 = (edgeR > 0.90f) ? 10u : 13u; }
                                    else { outlineA = (sh.flags & 8u) ? 12u : (isSilk ? 7u : 10u); alpha16 = std::min(alpha16, outlineA); }
                                } else if (isBelugaP) {
                                    baseCol = backFace ? sh.colA : lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf((v + 1.0f) * 6.5f + 3.0f, 0.0f, 16.0f)));
                                } else {
                                    baseCol = lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf(u * 14.0f + (v > 0.0f ? 3.0f : 0.0f), 0.0f, 16.0f)));
                                }
                                keep = true;
                            }
                        }
                    } else if (kind == TriShaderKind::OctoArm) {
                        const float tipT = (u > 0.84f) ? ((u - 0.84f) * 6.25f) : 0.0f;
                        const float edgeR = v * v + tipT * tipT;
                        if (edgeR <= 1.03f) {
                            alpha16 = (u < 0.08f) ? static_cast<unsigned>(clampf(12.0f + u * 50.0f, 12.0f, 16.0f)) : 16u;
                            if (u >= 0.09f && (edgeR > 0.72f || fabsf(v) > 0.81f)) {
                                outlineA = (edgeR > 0.90f) ? 8u : 13u; alpha16 = outlineA;
                            } else if (v > 0.18f && u > 0.14f && u < 0.84f) {
                                const float scU = (u - 0.14f) * 5.714f;
                                const float du = (scU - float(int(scU))) - 0.50f;
                                const float dv = (v - 0.52f) * 2.15f;
                                const float d2 = du * du * 2.8f + dv * dv;
                                baseCol = (d2 < 0.52f) ? sh.colC
                                        : (d2 < 0.82f) ? lerp565Fast(sh.colC, sh.colD, 9u)
                                                       : lerp565Fast(sh.colA, sh.colC, 6u);
                            } else {
                                baseCol = lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf(u * 14.0f, 0.0f, 16.0f)));
                            }
                            keep = true;
                        }
                    } else if (kind == TriShaderKind::Solid) {
                        alpha16 = sh.maxOutlineA ? sh.maxOutlineA : 16u;
                        baseCol = (sh.colA == sh.colB) ? sh.colA : lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf(u * 16.0f, 0.0f, 16.0f)));
                        keep = true;
                    } else { // Peduncle / Turtle Neck
                        if (sh.flags & 16u) {
                            baseCol = (v > 0.28f) ? sh.colB : (v < -0.22f ? sh.colC : sh.colA);
                        } else {
                            baseCol = lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf((v + 1.0f) * 8.0f, 0.0f, 16.0f)));
                        }
                        keep = true;
                    }
                    if (keep && alpha16 > 0u) {
                        if (zInX && writeZ && alpha16 >= 8u && zQ > zRow[px]) zRow[px] = zQ;
                        uint16_t outCol;
                        if (outlineA > 0u) {
                            outCol = triInkOut;
                        } else {
                            const uint32_t s = ((packRgb565(baseCol) * cl.keepW + cl.biasPack) >> 4) & 0x07E0F81Fu;
                            outCol = uint16_t(s | (s >> 16));
                        }
                        if (alpha16 >= 16u) dstRow[px] = outCol;
                        else blendPixel(dstRow[px], outCol, alpha16);
                    }
                }
            } else if (entered) {
                break;
            }
            e0 += dE0X; e1 += dE1X; e2 += dE2X;
            u += duDx; v += dvDx; wz += dwzDx;
        }
        e0Row += dE0Y; e1Row += dE1Y; e2Row += dE2Y;
        uRow += duDy; vRow += dvDy; wzRow += dwzDy;
    }
}

// 3. Zero-IRAM Fast Collapsed Rasterizer for 1x Live-Tank BelugaFluke, TurtleWing & TurtleHind!
__attribute__((noinline))
static void rasterTri3DFastSpecial(uint16_t *p, const TriVert3D &aIn, const TriVert3D &bIn, const TriVert3D &cIn,
                                   const Shade3DCtx &sc, const TriShaderParams &sh,
                                   MicroZBuf *zBuf, bool writeZ, int16_t zBias) {
    const TriVert3D *pv0 = &aIn, *pv1 = &bIn, *pv2 = &cIn;
    float area = (pv1->sx - pv0->sx) * (pv2->sy - pv0->sy) - (pv1->sy - pv0->sy) * (pv2->sx - pv0->sx);
    if (fabsf(area) < 0.04f) return;
    if (area < 0.0f) { std::swap(pv1, pv2); area = -area; }
    const TriVert3D &v0 = *pv0, &v1 = *pv1, &v2 = *pv2;
    const int minX = std::max(0, fastFloorI(std::min(v0.sx, std::min(v1.sx, v2.sx))));
    const int maxX = std::min(W - 1, fastCeilI(std::max(v0.sx, std::max(v1.sx, v2.sx))));
    const int minY = std::max(26, fastFloorI(std::min(v0.sy, std::min(v1.sy, v2.sy))));
    const int maxY = std::min(H - 1, fastCeilI(std::max(v0.sy, std::max(v1.sy, v2.sy))));
    if (minX > maxX || minY > maxY) return;

    const float invArea = fastRecip(area);
    const auto isTopLeft = [](const TriVert3D &p0, const TriVert3D &p1) -> bool {
        return (p1.sy < p0.sy) || (p1.sy == p0.sy && p1.sx > p0.sx);
    };
    const float dx12 = v2.sx - v1.sx, dy12 = v2.sy - v1.sy;
    const float dx20 = v0.sx - v2.sx, dy20 = v0.sy - v2.sy;
    const float dx01 = v1.sx - v0.sx, dy01 = v1.sy - v0.sy;
    const float d0x = -dy12 * invArea, d1x = -dy20 * invArea, d2x = -dy01 * invArea;
    const float d0y =  dx12 * invArea, d1y =  dx20 * invArea, d2y =  dx01 * invArea;
    const float fx0 = float(minX) + 0.5f, fy0 = float(minY) + 0.5f;
    const float e0F = dx12 * (fy0 - v1.sy) - dy12 * (fx0 - v1.sx);
    const float e1F = dx20 * (fy0 - v2.sy) - dy20 * (fx0 - v2.sx);
    const float e2F = dx01 * (fy0 - v0.sy) - dy01 * (fx0 - v0.sx);
    const float w0I = e0F * invArea, w1I = e1F * invArea, w2I = 1.0f - w0I - w1I;

    int32_t e0Row = int32_t(e0F * 256.0f) + (isTopLeft(v1, v2) ? 0 : 1);
    int32_t e1Row = int32_t(e1F * 256.0f) + (isTopLeft(v2, v0) ? 0 : 1);
    int32_t e2Row = int32_t(e2F * 256.0f) + (isTopLeft(v0, v1) ? 0 : 1);
    const int32_t dE0X = -int32_t(dy12 * 256.0f), dE1X = -int32_t(dy20 * 256.0f), dE2X = -int32_t(dy01 * 256.0f);
    const int32_t dE0Y =  int32_t(dx12 * 256.0f), dE1Y =  int32_t(dx20 * 256.0f), dE2Y =  int32_t(dx01 * 256.0f);

    float uRow = v0.u * w0I + v1.u * w1I + v2.u * w2I;
    float vRow = v0.v * w0I + v1.v * w1I + v2.v * w2I;
    const float duDx = v0.u * d0x + v1.u * d1x + v2.u * d2x;
    const float duDy = v0.u * d0y + v1.u * d1y + v2.u * d2y;
    const float dvDx = v0.v * d0x + v1.v * d1x + v2.v * d2x;
    const float dvDy = v0.v * d0y + v1.v * d1y + v2.v * d2y;
    constexpr float zSc = 64.0f * 256.0f;
    const float wz0F   = (v0.wz * w0I + v1.wz * w1I + v2.wz * w2I) * zSc;
    const float dwzDxF = (v0.wz * d0x + v1.wz * d1x + v2.wz * d2x) * zSc;
    const float dwzDyF = (v0.wz * d0y + v1.wz * d1y + v2.wz * d2y) * zSc;
    if (fabsf(wz0F) > 1.0e9f || fabsf(dwzDxF) > 2.0e8f || fabsf(dwzDyF) > 2.0e8f) return;
    uint32_t wzRow = static_cast<uint32_t>(static_cast<int32_t>(wz0F));
    const uint32_t dwzDx = static_cast<uint32_t>(static_cast<int32_t>(dwzDxF));
    const uint32_t dwzDy = static_cast<uint32_t>(static_cast<int32_t>(dwzDyF));

    bool backFace = false;
    unsigned sssA = 0u, keyA = 0u, shadeA = 0u, bounceA = 0u, silA = 0u;
    uint32_t inkPack = 0u; uint16_t triInkOut = 0u;
    computeTriLightBase(v0, v1, v2, sc, sh, 0.0f, backFace, sssA, keyA, shadeA, bounceA, silA, inkPack, triInkOut);
    const CollapsedTriLight cl = collapseLightBlend(sc, sssA, keyA, shadeA, bounceA, 0u, 0u);

    const TriShaderKind kind = sh.kind;
    const int zOx = (zBuf && zBuf->data) ? zBuf->ox : 0;
    const int zOy = (zBuf && zBuf->data) ? zBuf->oy : 0;
    const int zW  = (zBuf && zBuf->data) ? zBuf->w  : 0;
    const int zH  = (zBuf && zBuf->data) ? zBuf->h  : 0;
    int16_t *const zData = (zBuf && zBuf->data) ? zBuf->data : nullptr;

    for (int py = minY; py <= maxY; ++py) {
        uint16_t *dstRow = p + py * W;
        const int zLy = py - zOy;
        int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
        int32_t e0 = e0Row, e1 = e1Row, e2 = e2Row;
        uint32_t wz = wzRow;
        float u = uRow, v = vRow;
        bool entered = false;
        for (int px = minX; px <= maxX; ++px) {
            if ((e0 | e1 | e2) >= 0) {
                entered = true;
                const int16_t zQ = static_cast<int16_t>(static_cast<int32_t>(wz) >> 8);
                const bool zInX = (zRow != nullptr && unsigned(px - zOx) < unsigned(zW));
                if (!zInX || (int(zQ) + int(zBias) >= int(zRow[px]))) {
                    uint16_t baseCol = 0;
                    unsigned alpha16 = 16u, outlineA = 0u;
                    bool keep = false;
                    switch (kind) {
                        case TriShaderKind::BelugaFluke: {
                            const float av = fabsf(v), av2 = av * av, av4 = av2 * av2;
                            const float petal = fastSin(clampf(av * 2.55f, 0.0f, 3.1415926f));
                            const float uLim = (0.60f + 0.40f * petal) * (1.0f - 0.12f * av4);
                            const float uMin = 0.06f * av2;
                            if (u >= uMin && u <= uLim && av <= 0.98f) {
                                const float edgeDist = uLim - u;
                                if (u > 0.10f && (edgeDist < 0.060f || av > 0.93f || (av > 0.36f && (u - uMin) < 0.050f))) {
                                    outlineA = (edgeDist < 0.032f || av > 0.95f) ? 8u : 10u; alpha16 = outlineA;
                                } else if (backFace) {
                                    baseCol = lerp565Fast(sh.colC, sh.colA, static_cast<unsigned>(clampf(u * 4.5f + 12.0f, 0.0f, 16.0f)));
                                } else {
                                    baseCol = lerp565Fast(sh.colB, sh.colA, static_cast<unsigned>(clampf(u * 5.0f + av * 2.2f + 11.2f, 0.0f, 16.0f)));
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::TurtleWing:
                        case TriShaderKind::TurtleHind: {
                            const bool isTWing = (kind == TriShaderKind::TurtleWing);
                            const float tipU = isTWing
                                ? (u > 0.74f ? ((u - 0.74f) * (1.0f / 0.26f)) : 0.0f)
                                : (u > 0.64f ? ((u - 0.64f) * (1.0f / 0.36f)) : 0.0f);
                            const float edgeR = v * v + tipU * tipU;
                            if (edgeR <= 1.02f) {
                                alpha16 = (isTWing && u < 0.08f) ? static_cast<unsigned>(clampf(11.0f + u * 62.0f, 11.0f, 16.0f)) : 16u;
                                if (u >= (isTWing ? 0.12f : 0.16f) && (edgeR > (isTWing ? 0.80f : 0.82f) || fabsf(v) > 0.86f)) {
                                    outlineA = (edgeR > 0.92f) ? 10u : 13u; alpha16 = outlineA;
                                } else if (isTWing) {
                                    if (backFace) baseCol = (v > 0.44f) ? sh.colB : (v < -0.20f ? sh.colD : sh.colC);
                                    else if (v > 0.54f) baseCol = sh.colB;
                                    else if (v < -0.58f) baseCol = sh.colF;
                                    else if (u > 0.16f && u < 0.86f) {
                                        const float s0 = (u - 0.34f) * (u - 0.34f) * 32.0f + (v - 0.04f) * (v - 0.04f) * 7.2f;
                                        const float s1 = (u - 0.56f) * (u - 0.56f) * 36.0f + (v + 0.12f) * (v + 0.12f) * 8.2f;
                                        const float s2 = (u - 0.72f) * (u - 0.72f) * 46.0f + (v - 0.06f) * (v - 0.06f) * 9.5f;
                                        baseCol = (s0 < 0.85f || s1 < 0.82f || s2 < 0.78f) ? sh.colE : sh.colA;
                                    } else {
                                        baseCol = sh.colA;
                                    }
                                } else {
                                    if (backFace || v > 0.60f) baseCol = sh.colB;
                                    else {
                                        const float s0 = (u - 0.52f) * (u - 0.52f) * 28.0f + (v + 0.08f) * (v + 0.08f) * 8.0f;
                                        baseCol = (s0 < 0.78f) ? sh.colC : sh.colA;
                                    }
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::JellyTent: {
                            const bool frilly = (sh.flags & 1u) != 0u;
                            const float av = fabsf(v);
                            float widthLim = 1.0f;
                            if (frilly) {
                                const float cyc = u * 4.0f;
                                const float d = (cyc - float(int(cyc))) - 0.5f;
                                widthLim = 0.74f + 0.26f * (1.0f - 4.0f * d * d);
                            }
                            const float tipT = (u > 0.82f) ? ((u - 0.82f) * 5.55f) : 0.0f;
                            const float invWL = frilly ? fastRecip(widthLim) : 1.0f;
                            const float avN = av * invWL;
                            const float edgeR = avN * avN + tipT * tipT;
                            if (edgeR <= 1.02f) {
                                const float tipFade = (u > 0.74f) ? clampf(1.0f - (u - 0.74f) * 1.25f, 0.58f, 1.0f) : 1.0f;
                                const unsigned bA = sh.maxOutlineA ? unsigned(sh.maxOutlineA) : 12u;
                                const unsigned rA = (u < 0.14f)
                                    ? static_cast<unsigned>(clampf(7.0f + u * float(bA) * 4.2f, 7.0f, float(bA)))
                                    : static_cast<unsigned>(clampf(float(bA) * tipFade, 7.0f, 15.0f));
                                if (u > 0.08f && (edgeR > 0.74f || avN > 0.82f)) {
                                    alpha16 = std::min(14u, rA);
                                    baseCol = sh.colD;
                                } else {
                                    alpha16 = rA;
                                    baseCol = (u < 0.46f)
                                        ? lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf(u * 34.0f, 0.0f, 16.0f)))
                                        : lerp565Fast(sh.colB, sh.colC, static_cast<unsigned>(clampf((u - 0.46f) * 30.0f, 0.0f, 16.0f)));
                                    if (av < (frilly ? 0.30f : 0.24f)) baseCol = lerp565Fast(baseCol, sh.colD, frilly ? 6u : 4u);
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::AxoGill: {
                            const float av = fabsf(v);
                            const float bulb = 0.78f + 0.24f * (4.0f * u * (1.0f - u));
                            const float sd = (u * 2.5f - float(int(u * 2.5f))) - 0.5f;
                            const float lim = clampf(bulb + 0.07f * (1.0f - 4.0f * sd * sd), 0.56f, 1.04f);
                            const float tipT = (u > 0.64f) ? ((u - 0.64f) * 2.78f) : 0.0f;
                            const float avN = av * fastRecip(lim);
                            const float edgeR = avN * avN + tipT * tipT;
                            if (edgeR <= 1.04f) {
                                alpha16 = (u < 0.08f) ? 13u : 16u;
                                if (u >= 0.08f && (edgeR > 0.72f || avN > 0.82f)) {
                                    outlineA = (edgeR > 0.90f) ? 6u : 10u; alpha16 = outlineA;
                                } else if (av < 0.28f && u < 0.76f) {
                                    baseCol = sh.colC;
                                } else {
                                    baseCol = lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf(u * 14.5f, 0.0f, 16.0f)));
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::AxoLeg: {
                            const float av = fabsf(v);
                            float uLim = 1.0f;
                            if (u > 0.68f) {
                                const float toeF = (v + 1.0f) * 1.5f;
                                const float dToe = fabsf((toeF - float(int(toeF))) - 0.5f) * 2.0f;
                                uLim = 1.0f - 0.11f * dToe * dToe - 0.12f * av * av;
                            }
                            if (u <= uLim && av <= 1.02f) {
                                if (u >= 0.14f && (av > 0.76f || u > uLim - 0.14f)) {
                                    outlineA = (av > 0.90f) ? 8u : 12u; alpha16 = outlineA;
                                } else {
                                    baseCol = backFace ? sh.colB : sh.colA;
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::AxoTail: {
                            const float av = fabsf(v);
                            const float ruf = u * 2.5f;
                            const float rd = (ruf - float(int(ruf))) - 0.5f;
                            const float wave = 1.0f - 4.0f * rd * rd;
                            const float env = (0.68f + 0.32f * (1.0f - (u - 0.42f) * (u - 0.42f) * 2.2f)) * (0.93f + 0.07f * wave);
                            const float tipT = (u > 0.70f) ? ((u - 0.70f) * 3.33f) : 0.0f;
                            const float maxV = std::max(0.20f, env * (1.0f - 0.62f * tipT * tipT));
                            if (av <= maxV && u <= 1.0f) {
                                if (u > 0.06f && (av > maxV - 0.14f || u > 0.93f)) {
                                    outlineA = (av > maxV - 0.06f) ? 8u : 12u; alpha16 = outlineA;
                                } else {
                                    const float coreMaxV = 0.42f * (1.0f - 0.62f * u);
                                    if (av <= coreMaxV && u < 0.84f) {
                                        alpha16 = 16u;
                                        const float cb = clampf((av * fastRecip(std::max(0.08f, coreMaxV)) - 0.55f) * 2.2f, 0.0f, 1.0f);
                                        baseCol = lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(cb * 10.0f));
                                    } else {
                                        alpha16 = 14u;
                                        baseCol = lerp565Fast(sh.colB, sh.colC, static_cast<unsigned>(clampf(u * 10.0f + wave * 4.0f, 0.0f, 16.0f)));
                                    }
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::SeahorsePart: {
                            if (sh.flags & 1u) { // Crest / Dorsal Fan
                                if (v >= 0.0f && u >= 0.0f && u <= 1.0f) {
                                    const float scF = u * sh.pleatGain;
                                    const float sf = scF - float(int(scF));
                                    const float sd = sf - 0.5f;
                                    const float lobe = 1.0f - 4.0f * sd * sd;
                                    const float endT = 1.0f - (2.0f * u - 1.0f) * (2.0f * u - 1.0f);
                                    const float vMax = (0.64f + 0.36f * lobe) * clampf(0.50f + endT * 0.90f, 0.34f, 1.0f);
                                    if (v <= vMax) {
                                        alpha16 = (sh.flags & 2u) ? 13u : 15u;
                                        if (v > vMax - 0.19f || u < 0.05f || u > 0.95f) {
                                            outlineA = (v > vMax - 0.09f) ? 8u : 12u; alpha16 = outlineA;
                                        } else {
                                            const bool onRay = (fabsf(sf - 0.5f) < 0.14f) && (v > 0.18f) && (v < vMax - 0.24f);
                                            baseCol = onRay ? sh.colB : sh.colA;
                                        }
                                        keep = true;
                                    }
                                }
                            } else { // Spiral Tail
                                const float av = fabsf(v);
                                const float tipT = (u > 0.86f) ? ((u - 0.86f) * 7.14f) : 0.0f;
                                const float edgeR = av * av + tipT * tipT;
                                if (edgeR <= 1.04f) {
                                    if (u >= 0.06f && (edgeR > 0.72f || av > 0.80f)) {
                                        outlineA = (edgeR > 0.90f) ? 9u : 12u; alpha16 = outlineA;
                                    } else if (u < 0.36f && v < -0.18f) {
                                        baseCol = sh.colB;
                                    } else if (u > 0.24f && u < 0.94f && av < 0.52f) {
                                        const float rep = (u - 0.24f) * 9.2f;
                                        const float rf = rep - float(int(rep));
                                        baseCol = (rf > 0.30f && rf < 0.62f) ? sh.colC : sh.colA;
                                    } else {
                                        baseCol = sh.colA;
                                    }
                                    keep = true;
                                }
                            }
                            break;
                        }
                        case TriShaderKind::SeadragonPart: {
                            if (sh.flags & 1u) { // Leaf Frond
                                if (u >= 0.0f && u <= 1.0f) {
                                    const float av = fabsf(v);
                                    const float lc = u * sh.pleatGain;
                                    const float ld = (lc - float(int(lc))) - 0.5f;
                                    const float wave = 1.0f - 4.0f * ld * ld;
                                    const float stemEnv = (u < 0.20f) ? (0.30f + u * 3.50f) : 1.0f;
                                    const float tipT = (u > 0.72f) ? ((u - 0.72f) * 3.57f) : 0.0f;
                                    const float maxV = clampf(stemEnv * (0.74f + 0.28f * wave) * (1.0f - 0.60f * tipT * tipT), 0.14f, 1.04f);
                                    if (av <= maxV) {
                                        if (u >= 0.08f && (av > maxV - 0.15f || u > 0.93f)) {
                                            outlineA = (av > maxV - 0.07f) ? 6u : 9u; alpha16 = outlineA;
                                        } else {
                                            alpha16 = sh.maxOutlineA ? unsigned(sh.maxOutlineA) : 13u;
                                            if (av < 0.11f && u > 0.12f && u < 0.82f) {
                                                baseCol = lerp565Fast(sh.colD, sh.colB, static_cast<unsigned>(clampf((u - 0.12f) * 14.0f, 0.0f, 12.0f)));
                                            } else if (u < 0.52f) {
                                                baseCol = lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf(u * 28.0f + av * 5.0f, 0.0f, 16.0f)));
                                            } else {
                                                baseCol = lerp565Fast(sh.colB, sh.colC, static_cast<unsigned>(clampf((u - 0.52f) * 33.0f, 0.0f, 16.0f)));
                                            }
                                        }
                                        keep = true;
                                    }
                                }
                            } else { // Spiral Dragon Tail
                                const float av = fabsf(v);
                                const float tipT = (u > 0.88f) ? ((u - 0.88f) * 8.33f) : 0.0f;
                                const float edgeR = av * av + tipT * tipT;
                                if (edgeR <= 1.04f) {
                                    if (u >= 0.05f && (edgeR > 0.72f || av > 0.80f)) {
                                        outlineA = (edgeR > 0.90f) ? 8u : 11u; alpha16 = outlineA;
                                    } else {
                                        bool ringHit = false;
                                        if (u > 0.22f) {
                                            const float rep = (u - 0.22f) * 10.5f;
                                            const float rf = rep - float(int(rep));
                                            ringHit = (rf > 0.42f && rf < 0.64f);
                                        }
                                        if (ringHit) baseCol = sh.colD;
                                        else if (v > 0.34f && u < 0.50f) baseCol = sh.colC;
                                        else if (v < -0.18f) baseCol = lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf((0.2f - v) * 14.0f, 0.0f, 16.0f)));
                                        else baseCol = sh.colA;
                                    }
                                    keep = true;
                                }
                            }
                            break;
                        }
                        default:
                            break;
                    }
                    if (keep && alpha16 > 0u) {
                        if (zInX && writeZ && alpha16 >= 8u && zQ > zRow[px]) zRow[px] = zQ;
                        uint16_t outCol;
                        if (outlineA > 0u) {
                            outCol = triInkOut;
                        } else {
                            const uint32_t s = ((packRgb565(baseCol) * cl.keepW + cl.biasPack) >> 4) & 0x07E0F81Fu;
                            outCol = uint16_t(s | (s >> 16));
                        }
                        if (alpha16 >= 16u) dstRow[px] = outCol;
                        else blendPixel(dstRow[px], outCol, alpha16);
                    }
                }
            } else if (entered) {
                break;
            }
            e0 += dE0X; e1 += dE1X; e2 += dE2X;
            u += duDx; v += dvDx; wz += dwzDx;
        }
        e0Row += dE0Y; e1Row += dE1Y; e2Row += dE2Y;
        uRow += duDy; vRow += dvDy; wzRow += dwzDy;
    }
}

// Single Unified Watertight Incremental Barycentric 3D Triangle Rasterizer (general HD / special species fallback)
// ZERO callx8 libm calls in inner pixel loop; 4A Storybook Velvet shading + animated 3D water caustics!
__attribute__((noinline))
static void rasterTri3DGeneral(uint16_t *p, const TriVert3D &aIn, const TriVert3D &bIn, const TriVert3D &cIn,
                        const Shade3DCtx &sc, const TriShaderParams &sh,
                        MicroZBuf *zBuf = nullptr, bool writeZ = true, int16_t zBias = 0,
                        float silInkThresh = 0.0f) {
    const TriVert3D *pv0 = &aIn, *pv1 = &bIn, *pv2 = &cIn;
    float area = (pv1->sx - pv0->sx) * (pv2->sy - pv0->sy) - (pv1->sy - pv0->sy) * (pv2->sx - pv0->sx);
    if (fabsf(area) < 0.04f) return;
    if (area < 0.0f) {
        std::swap(pv1, pv2);
        area = -area;
    }
    const TriVert3D &v0 = *pv0, &v1 = *pv1, &v2 = *pv2;
    const float invArea = fastRecip(area);

    const int minX = std::max(0, fastFloorI(std::min(v0.sx, std::min(v1.sx, v2.sx))));
    const int maxX = std::min(W - 1, fastCeilI(std::max(v0.sx, std::max(v1.sx, v2.sx))));
    const int minY = std::max(26, fastFloorI(std::min(v0.sy, std::min(v1.sy, v2.sy))));
    const int maxY = std::min(H - 1, fastCeilI(std::max(v0.sy, std::max(v1.sy, v2.sy))));
    if (minX > maxX || minY > maxY) return;

    const auto isTopLeft = [](const TriVert3D &p0, const TriVert3D &p1) -> bool {
        return (p1.sy < p0.sy) || (p1.sy == p0.sy && p1.sx > p0.sx);
    };
    const float bias0 = isTopLeft(v1, v2) ? 0.0f : -1e-4f;
    const float bias1 = isTopLeft(v2, v0) ? 0.0f : -1e-4f;
    const float bias2 = isTopLeft(v0, v1) ? 0.0f : -1e-4f;

    const float dx12 = v2.sx - v1.sx, dy12 = v2.sy - v1.sy;
    const float dx20 = v0.sx - v2.sx, dy20 = v0.sy - v2.sy;
    const float dx01 = v1.sx - v0.sx, dy01 = v1.sy - v0.sy;

    const float d0x = -dy12 * invArea, d1x = -dy20 * invArea, d2x = -dy01 * invArea;
    const float d0y =  dx12 * invArea, d1y =  dx20 * invArea, d2y =  dx01 * invArea;

    const float duDx  = v0.u  * d0x + v1.u  * d1x + v2.u  * d2x;
    const float duDy  = v0.u  * d0y + v1.u  * d1y + v2.u  * d2y;
    const float dvDx  = v0.v  * d0x + v1.v  * d1x + v2.v  * d2x;
    const float dvDy  = v0.v  * d0y + v1.v  * d1y + v2.v  * d2y;
    const float dnxDx = v0.nx * d0x + v1.nx * d1x + v2.nx * d2x;
    const float dnxDy = v0.nx * d0y + v1.nx * d1y + v2.nx * d2y;
    const float dnyDx = v0.ny * d0x + v1.ny * d1x + v2.ny * d2x;
    const float dnyDy = v0.ny * d0y + v1.ny * d1y + v2.ny * d2y;
    const float dnzDx = v0.nz * d0x + v1.nz * d1x + v2.nz * d2x;
    const float dnzDy = v0.nz * d0y + v1.nz * d1y + v2.nz * d2y;
    const float daoDx = v0.ao * d0x + v1.ao * d1x + v2.ao * d2x;
    const float daoDy = v0.ao * d0y + v1.ao * d1y + v2.ao * d2y;
    const float dwzDx = v0.wz * d0x + v1.wz * d1x + v2.wz * d2x;
    const float dwzDy = v0.wz * d0y + v1.wz * d1y + v2.wz * d2y;

    const float fx0 = float(minX) + 0.5f;
    const float fy0 = float(minY) + 0.5f;
    float e0Row = dx12 * (fy0 - v1.sy) - dy12 * (fx0 - v1.sx);
    float e1Row = dx20 * (fy0 - v2.sy) - dy20 * (fx0 - v2.sx);
    float e2Row = dx01 * (fy0 - v0.sy) - dy01 * (fx0 - v0.sx);
    const float w0Init = e0Row * invArea, w1Init = e1Row * invArea, w2Init = 1.0f - w0Init - w1Init;
    float uRow  = v0.u  * w0Init + v1.u  * w1Init + v2.u  * w2Init;
    float vRow  = v0.v  * w0Init + v1.v  * w1Init + v2.v  * w2Init;
    float nxRow = v0.nx * w0Init + v1.nx * w1Init + v2.nx * w2Init;
    float nyRow = v0.ny * w0Init + v1.ny * w1Init + v2.ny * w2Init;
    float nzRow = v0.nz * w0Init + v1.nz * w1Init + v2.nz * w2Init;
    float aoRow = v0.ao * w0Init + v1.ao * w1Init + v2.ao * w2Init;
    float wzRow = v0.wz * w0Init + v1.wz * w1Init + v2.wz * w2Init;

    const float invSilInk = (silInkThresh > 0.0f) ? (1.0f / silInkThresh) : 0.0f;
    const float texWf = float(sh.texW);
    const float texHf = float(sh.texH);
    const int texWMax = sh.texW - 1;
    const int texHMax = sh.texH - 1;
    static constexpr float bayer3[4] = {0.125f, 0.625f, 0.875f, 0.375f};

    for (int py = minY; py <= maxY; ++py) {
        uint16_t *dstRow = p + py * W;
        const int bRow = (py & 1) << 1;
        float e0 = e0Row, e1 = e1Row, e2 = e2Row;
        float u = uRow, v = vRow, nx = nxRow, ny = nyRow, nz = nzRow, aoVal = aoRow, wzVal = wzRow;
        bool entered = false;
        for (int px = minX; px <= maxX; ++px) {
            if (e0 >= bias0 && e1 >= bias1 && e2 >= bias2) {
                entered = true;
                const int16_t zQ = static_cast<int16_t>(clampf(wzVal * 64.0f, -31000.0f, 31000.0f));
                if (!zBuf || zBuf->test(px, py, zQ, zBias)) {
                    const bool backFace = (nz < 0.0f);
                    uint16_t baseCol = 0;
                    unsigned alpha16 = 16u;
                    unsigned outlineA = 0u;
                    float specMul = 0.70f;
                    float sssAmt = 0.0f;
                    float pleatN = 0.0f;
                    bool keep = false;

                    switch (sh.kind) {
                        case TriShaderKind::TexFin: {
                            if (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f && sh.tex) {
                                if (sh.flags & 32u) {
                                    // Live-tank 1x fast 1-tap lookup on 4x-supersampled 64x64/64x32 fin atlas (4x fewer OPI PSRAM reads!)
                                    const int tx0 = std::min(texWMax, std::max(0, int(u * texWf)));
                                    const int ty0 = std::min(texHMax, std::max(0, int(v * texHf)));
                                    const uint32_t t00 = sh.tex[ty0 * sh.texW + tx0];
                                    const unsigned rawA = (t00 >> 16) & 15u;
                                    if (rawA >= 2u) {
                                        uint16_t c = uint16_t(t00);
                                        if (sh.rMap) {
                                            c = uint16_t((sh.rMap[(c >> 11) & 31u] << 11) |
                                                         (sh.gMap[(c >> 5) & 63u] << 5) |
                                                         sh.bMap[c & 31u]);
                                        }
                                        if (((t00 >> 20) & 1u) && sh.maxOutlineA > 0u) {
                                            outlineA = std::min(unsigned(sh.maxOutlineA), rawA + 1u);
                                            alpha16 = outlineA;
                                        } else {
                                            alpha16 = (sh.flags & 1u) ? std::min(14u, rawA) : std::min(16u, rawA + 1u);
                                        }
                                        baseCol = c;
                                        specMul = sh.specMul;
                                        const float sssT = (sh.flags & 4u) ? v : u;
                                        sssAmt = clampf(sh.sssBase + sssT * sh.sssSlope, 0.0f, 0.94f);
                                        if (sh.pleatGain > 0.01f) {
                                            pleatN = float(int((t00 >> 21) & 0xFFu) - 128) * (1.0f / 127.0f) * sh.pleatGain;
                                        }
                                        keep = true;
                                    }
                                } else {
                                    const float uF = clampf(u * texWf - 0.5f, 0.0f, float(texWMax));
                                    const float vF = clampf(v * texHf - 0.5f, 0.0f, float(texHMax));
                                    const int tx0 = int(uF);
                                    const int ty0 = int(vF);
                                    const int tx1 = (tx0 < texWMax) ? (tx0 + 1) : texWMax;
                                    const int ty1 = (ty0 < texHMax) ? (ty0 + 1) : texHMax;
                                    const unsigned fu = static_cast<unsigned>((uF - float(tx0)) * 16.0f);
                                    const unsigned fv = static_cast<unsigned>((vF - float(ty0)) * 16.0f);
                                    const uint32_t *r0 = sh.tex + ty0 * sh.texW;
                                    const uint32_t *r1 = sh.tex + ty1 * sh.texW;
                                    const uint32_t t00 = r0[tx0], t10 = r0[tx1], t01 = r1[tx0], t11 = r1[tx1];
                                    const unsigned a00 = (t00 >> 16) & 15u, a10 = (t10 >> 16) & 15u;
                                    const unsigned a01 = (t01 >> 16) & 15u, a11 = (t11 >> 16) & 15u;
                                    const unsigned w00 = (16u - fu) * (16u - fv);
                                    const unsigned w10 = fu * (16u - fv);
                                    const unsigned w01 = (16u - fu) * fv;
                                    const unsigned w11 = fu * fv;
                                    const unsigned aw00 = a00 * w00, aw10 = a10 * w10, aw01 = a01 * w01, aw11 = a11 * w11;
                                    const unsigned aSum = aw00 + aw10 + aw01 + aw11;
                                    const unsigned rawA = (aSum + 128u) >> 8;
                                    if (rawA >= 2u) {
                                        uint16_t c = bilerp565(uint16_t(t00), uint16_t(t10), uint16_t(t01), uint16_t(t11), fu, fv);
                                        if (sh.rMap) {
                                            c = uint16_t((sh.rMap[(c >> 11) & 31u] << 11) |
                                                         (sh.gMap[(c >> 5) & 63u] << 5) |
                                                         sh.bMap[c & 31u]);
                                        }
                                        const unsigned inkNum = (((t00 >> 20) & 1u) ? aw00 : 0u) +
                                                                (((t10 >> 20) & 1u) ? aw10 : 0u) +
                                                                (((t01 >> 20) & 1u) ? aw01 : 0u) +
                                                                (((t11 >> 20) & 1u) ? aw11 : 0u);
                                        if (inkNum * 2u >= aSum && sh.maxOutlineA > 0u) {
                                            outlineA = std::min(unsigned(sh.maxOutlineA), rawA + 1u);
                                            alpha16 = outlineA;
                                        } else {
                                            if (inkNum * 4u >= aSum && sh.maxOutlineA > 0u) {
                                                const uint16_t softInk = uint16_t(sc.inkTopPack | (sc.inkTopPack >> 16));
                                                c = lerp565Fast(c, softInk, (sh.maxOutlineA <= 9u) ? 3u : 5u);
                                            }
                                            alpha16 = (sh.flags & 1u) ? std::min(14u, rawA) : std::min(16u, rawA + 1u);
                                        }
                                        baseCol = c;
                                        specMul = sh.specMul;
                                        const float sssT = (sh.flags & 4u) ? v : u;
                                        sssAmt = clampf(sh.sssBase + sssT * sh.sssSlope, 0.0f, 0.94f);
                                        if (sh.pleatGain > 0.01f) {
                                            const uint32_t pSrc = (fu >= 8u) ? ((fv >= 8u) ? t11 : t10) : ((fv >= 8u) ? t01 : t00);
                                            pleatN = float(int((pSrc >> 21) & 0xFFu) - 128) * (1.0f / 127.0f) * sh.pleatGain;
                                        }
                                        keep = true;
                                    }
                                }
                            }
                            break;
                        }
                        case TriShaderKind::Peduncle: {
                            specMul = sh.specMul;
                            sssAmt = sh.sssBase;
                            if (sh.flags & 16u) {
                                // Turtle neck 3-band shading
                                baseCol = (v > 0.32f) ? sh.colB : ((v < -0.55f) ? sh.colC : sh.colA);
                            } else {
                                const unsigned t16 = static_cast<unsigned>(clampf((v + 1.0f) * 8.0f, 0.0f, 16.0f));
                                baseCol = lerp565Fast(sh.colA, sh.colB, t16);
                            }
                            keep = true;
                            break;
                        }
                        case TriShaderKind::BelugaFluke: {
                            const float av = fabsf(v);
                            const float av2 = av * av;
                            const float av4 = av2 * av2;
                            // Plump, chubby, smoothly rounded beluga.png snowy heart-fluke lobes:
                            // Soft central heart cleft (u=0.60 at v=0), full broad rounded petals across av~0.25..0.85,
                            // pillowy rounded outer tips with crisp 1px crayon contour (ZERO skinny Y-prongs or bunny ears!)
                            const float petal = fastSin(clampf(av * 2.55f, 0.0f, 3.1415926f));
                            const float uLim = (0.60f + 0.40f * petal) * (1.0f - 0.12f * av4);
                            const float uMin = 0.06f * av2;
                            if (u >= uMin && u <= uLim && av <= 0.98f) {
                                specMul = 0.54f;
                                sssAmt = backFace ? 0.22f : 0.14f;
                                const float edgeDist = uLim - u;
                                const float leadDist = u - uMin;
                                const bool outerRim = (u > 0.10f) && (edgeDist < 0.060f || av > 0.93f || (av > 0.36f && leadDist < 0.050f));
                                if (outerRim) {
                                    baseCol = sh.colD;
                                    outlineA = (edgeDist < 0.032f || av > 0.95f) ? 8u : 10u;
                                    alpha16 = outlineA;
                                } else if (backFace) {
                                    // Warm luminous snow-white matching Beluga's rump seamlessly (gentle baby-sky underside near root!)
                                    baseCol = lerp565Fast(sh.colC, sh.colA, static_cast<unsigned>(clampf(u * 4.5f + 12.0f, 0.0f, 16.0f)));
                                } else {
                                    // Bright creamy snow-white top lobes flowing cleanly from curved whale tail stock!
                                    baseCol = lerp565Fast(sh.colB, sh.colA, static_cast<unsigned>(clampf(u * 5.0f + av * 2.2f + 11.2f, 0.0f, 16.0f)));
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::Pectoral: {
                            const bool isBeluga = (sh.flags & 2u) != 0u;
                            const bool isLionFan = (sh.flags & 32u) != 0u;
                            const bool silkPec = (sh.flags & 1u) != 0u;
                            if (isLionFan) {
                                // Plush 3-feather zebra-striped Lionfish pectoral fan with soft rounded cream tips
                                const float av = fabsf(v);
                                const float rayF = (v + 1.0f) * 1.5f;
                                const int rayIdx = std::min(2, std::max(0, int(rayF)));
                                const float rayLocal = fabsf((rayF - float(rayIdx)) - 0.5f) * 2.0f;
                                const float maxU = 1.0f - 0.16f * av * av;
                                const float webLim = maxU * (0.58f + 0.16f * (1.0f - rayLocal));
                                const bool inSpine = (rayLocal < (0.64f + 0.10f * (1.0f - u))) && (u <= maxU);
                                const bool inBulb = (rayLocal < 0.68f) && (u > maxU - 0.18f) && (u <= maxU + 0.02f);
                                const bool inWeb = (u <= webLim) && (av < 0.95f);
                                if (inSpine || inBulb || inWeb) {
                                    specMul = 0.52f;
                                    sssAmt = inWeb && !inSpine ? 0.46f : 0.22f;
                                    if (inBulb) {
                                        if (rayLocal > 0.56f || u > maxU - 0.045f) { outlineA = 9u; alpha16 = 9u; baseCol = sh.colB; }
                                        else { alpha16 = 16u; baseCol = sh.colB; }
                                    } else if (inSpine) {
                                        if (u > webLim && rayLocal > 0.55f) { outlineA = 8u; alpha16 = 8u; baseCol = sh.colA; }
                                        else {
                                            const int band = int(u * 3.2f + float(rayIdx & 1) * 0.45f);
                                            baseCol = (band & 1) ? sh.colB : sh.colA;
                                            alpha16 = 16u;
                                        }
                                    } else {
                                        alpha16 = 11u;
                                        baseCol = sh.colC; // Soft translucent peach-salmon webbing
                                    }
                                    keep = true;
                                }
                                break;
                            }
                            const float tipU = isBeluga ? std::max(0.0f, (u - 0.48f) * (1.0f / 0.52f))
                                                        : std::max(0.0f, (u - 0.52f) * (1.0f / 0.48f));
                            const float edgeR = v * v + tipU * tipU;
                            if (edgeR <= (isBeluga ? 1.02f : 1.04f)) {
                                alpha16 = isBeluga ? 16u : (silkPec ? 12u : 15u);
                                specMul = isBeluga ? 0.55f : 0.65f;
                                sssAmt = isBeluga ? 0.10f : (backFace ? 0.42f : 0.32f);
                                if (u > (isBeluga ? 0.08f : 0.14f) &&
                                    (edgeR > (isBeluga ? 0.76f : 0.76f) || fabsf(v) > (isBeluga ? 0.84f : 0.82f))) {
                                    if (isBeluga) {
                                        baseCol = sh.colC;
                                        alpha16 = (edgeR > 0.90f) ? 10u : 13u;
                                    } else {
                                        outlineA = (sh.flags & 8u) ? 12u : (silkPec ? 7u : 10u);
                                        baseCol = sh.colA;
                                    }
                                } else if (isBeluga) {
                                    baseCol = backFace
                                        ? sh.colA
                                        : lerp565Fast(sh.colA, sh.colB, static_cast<unsigned>(clampf((v + 1.0f) * 6.5f + 3.0f, 0.0f, 16.0f)));
                                } else {
                                    const unsigned t16 = static_cast<unsigned>(clampf(u * 14.0f + (v > 0.0f ? 3.0f : 0.0f), 0.0f, 16.0f));
                                    baseCol = lerp565Fast(sh.colA, sh.colB, t16);
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::TurtleWing: {
                            const float tipU = std::max(0.0f, (u - 0.74f) * (1.0f / 0.26f));
                            const float edgeR = v * v + tipU * tipU;
                            if (edgeR <= 1.02f) {
                                alpha16 = (u < 0.08f) ? static_cast<unsigned>(clampf(11.0f + u * 62.0f, 11.0f, 16.0f)) : 16u;
                                specMul = backFace ? 0.45f : 0.62f;
                                sssAmt = backFace ? 0.42f : ((u > 0.65f) ? 0.34f : 0.14f);
                                if (u >= 0.12f && (edgeR > 0.80f || fabsf(v) > 0.86f)) {
                                    outlineA = (edgeR > 0.92f) ? 10u : 13u;
                                    baseCol = backFace ? sh.colC : sh.colA;
                                } else if (backFace) {
                                    if (v > 0.44f) { baseCol = sh.colB; specMul = 0.62f; }
                                    else if (v < -0.20f) { baseCol = sh.colD; }
                                    else {
                                        const float s0 = (u - 0.42f) * (u - 0.42f) * 34.0f + (v + 0.08f) * (v + 0.08f) * 9.0f;
                                        const float s1 = (u - 0.66f) * (u - 0.66f) * 42.0f + (v - 0.04f) * (v - 0.04f) * 10.0f;
                                        baseCol = (s0 < 0.68f || s1 < 0.64f) ? sh.colD : sh.colC;
                                    }
                                } else if (v > 0.54f) {
                                    baseCol = sh.colB; specMul = 0.75f;
                                } else if (v < -0.58f) {
                                    baseCol = sh.colF;
                                } else {
                                    baseCol = sh.colA;
                                    const float s0 = (u - 0.34f) * (u - 0.34f) * 32.0f + (v - 0.04f) * (v - 0.04f) * 7.2f;
                                    const float s1 = (u - 0.56f) * (u - 0.56f) * 36.0f + (v + 0.12f) * (v + 0.12f) * 8.2f;
                                    const float s2 = (u - 0.72f) * (u - 0.72f) * 46.0f + (v - 0.06f) * (v - 0.06f) * 9.5f;
                                    const float s3 = (u - 0.44f) * (u - 0.44f) * 48.0f + (v - 0.26f) * (v - 0.26f) * 11.0f;
                                    if (s0 < 0.85f || s1 < 0.82f || s2 < 0.78f || s3 < 0.72f) baseCol = sh.colE;
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::TurtleHind: {
                            const float tipU = std::max(0.0f, (u - 0.64f) * (1.0f / 0.36f));
                            const float edgeR = v * v + tipU * tipU;
                            if (edgeR <= 1.02f) {
                                specMul = 0.42f;
                                sssAmt = backFace ? 0.40f : 0.20f;
                                if (u >= 0.16f && (edgeR > 0.82f || fabsf(v) > 0.86f)) {
                                    outlineA = (edgeR > 0.92f) ? 9u : 12u;
                                    baseCol = backFace ? sh.colB : sh.colA;
                                } else if (backFace || v > 0.60f) {
                                    baseCol = sh.colB;
                                } else {
                                    const float s0 = (u - 0.52f) * (u - 0.52f) * 28.0f + (v + 0.08f) * (v + 0.08f) * 8.0f;
                                    const float s1 = (u - 0.74f) * (u - 0.74f) * 44.0f + (v - 0.18f) * (v - 0.18f) * 11.0f;
                                    baseCol = (s0 < 0.78f || s1 < 0.68f) ? sh.colC : sh.colA;
                                }
                                keep = true;
                            }
                            break;
                        }
                        case TriShaderKind::TurtleTail: {
                            specMul = 0.35f;
                            sssAmt = 0.12f;
                            if (u > 0.25f && fabsf(v) > (1.0f - u) * 0.72f) {
                                outlineA = 12u;
                                baseCol = sh.colA;
                            } else {
                                baseCol = (v > 0.25f) ? sh.colB : sh.colA;
                            }
                            keep = true;
                            break;
                        }
                        case TriShaderKind::Solid: {
                            specMul = sh.specMul;
                            sssAmt = sh.sssBase;
                            alpha16 = sh.maxOutlineA ? sh.maxOutlineA : 16u;
                            const unsigned t16 = static_cast<unsigned>(clampf(u * 16.0f, 0.0f, 16.0f));
                            baseCol = (sh.colA == sh.colB) ? sh.colA : lerp565Fast(sh.colA, sh.colB, t16);
                            keep = true;
                            break;
                        }
                        case TriShaderKind::OctoArm:
                        case TriShaderKind::JellyTent:
                        case TriShaderKind::AxoGill:
                        case TriShaderKind::AxoLeg:
                        case TriShaderKind::AxoTail:
                        case TriShaderKind::SeahorsePart:
                        case TriShaderKind::SeadragonPart:
                            break;
                        case TriShaderKind::Custom: {
                            if (sh.customFn) {
                                TriPixelOut po{};
                                po.alpha16 = 16u;
                                po.specMul = 0.65f;
                                if (sh.customFn(sh.customCtx, u, v, backFace, po) && po.alpha16 > 0u) {
                                    baseCol = po.col;
                                    alpha16 = po.alpha16;
                                    outlineA = po.outlineA;
                                    specMul = po.specMul;
                                    sssAmt = po.sssAmt;
                                    pleatN = po.pleatN;
                                    keep = true;
                                }
                            }
                            break;
                        }
                    }

                    if (keep && alpha16 > 0u) {
                        if (zBuf && writeZ && alpha16 >= 8u) zBuf->write(px, py, zQ);
                        float lnx = nx, lny = ny, lnz = nz;
                        if (pleatN != 0.0f) {
                            lny += pleatN * 0.40f;
                            lnx += pleatN * 0.22f;
                        }
                        const float nLen2 = lnx * lnx + lny * lny + lnz * lnz;
                        if (nLen2 > 0.72f && nLen2 < 1.32f) {
                            const float invN = 1.5f - 0.5f * nLen2;
                            lnx *= invN; lny *= invN; lnz *= invN;
                        } else if (nLen2 > 1e-4f) {
                            const float invN = invSqrtFast(nLen2);
                            lnx *= invN; lny *= invN; lnz *= invN;
                        } else {
                            lnx = 0.0f; lny = -0.25f; lnz = 0.968f;
                        }
                        if (lnz < 0.0f) { lnx = -lnx; lny = -lny; lnz = -lnz; }

                        // Subtle storybook crayon paper-tooth grain modulating dither (LUT avoids per-pixel int->float!)
                        static constexpr float kToothOff[8] = {-0.075f, -0.050f, -0.025f, 0.0f, 0.025f, 0.050f, 0.075f, 0.100f};
                        const unsigned tooth = ((unsigned(px) * 73u ^ unsigned(py) * 139u) & 7u);
                        const float bd = bayer3[bRow | (px & 1)] + kToothOff[tooth];
                        uint32_t s = 0;
                        if (outlineA > 0u) {
                            const bool topEdge = (lny < -0.50f);
                            s = topEdge ? sc.inkTopPack : sc.inkBotPack;
                            alpha16 = std::min(alpha16, outlineA);
                        } else {
                            s = packRgb565(baseCol);
                            const float ao = clampf(aoVal, 0.0f, 1.0f);
                            const float ndotl = lnx * sc.Lx + lny * sc.Ly + lnz * sc.Lz - ao * 0.36f;
                            const float fres = (lny < 0.34f) ? ((1.0f - lnz) * (1.0f - lnz) * clampf(0.58f - lny * 0.65f, 0.0f, 0.95f) * 0.76f) : 0.0f;
                            if (sssAmt > 0.02f && sc.sssGain > 0.05f && (ndotl > -0.28f || backFace)) {
                                const float sssBoost = backFace ? 1.08f : 1.0f;
                                const unsigned sa = std::min(5u, static_cast<unsigned>(sssAmt * sc.sssGain * 4.4f * sssBoost + bd));
                                if (sa > 0u) s = ((s * (16u - sa) + sc.sssPack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                            }
                            if (ndotl > 0.10f) {
                                const float fDa = clampf((ndotl - 0.10f) * sc.keyGain * 0.72f + fres * 0.76f, 0.0f, 1.0f) * 6.4f;
                                const unsigned da = std::min(6u, static_cast<unsigned>(fDa + bd));
                                if (da > 0u) s = ((s * (16u - da) + sc.rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
                            } else {
                                const bool silkBack = backFace && (sh.flags & 1u) && sssAmt > 0.38f;
                                const unsigned maxShade = silkBack ? 4u : ((backFace && sssAmt > 0.32f) ? 5u : ((sssAmt > 0.30f) ? 6u : 8u));
                                const float shadeAtt = silkBack ? 0.40f : ((backFace && sssAmt > 0.32f) ? 0.54f : (sssAmt > 0.30f ? 0.64f : 0.84f));
                                const float fSa = clampf((0.10f - ndotl) * sc.shadeGain * shadeAtt + ao * 0.26f, 0.0f, 0.90f) * float(maxShade);
                                const unsigned sa = std::min(maxShade, static_cast<unsigned>(fSa + bd));
                                if (sa > 0u) s = ((s * (16u - sa) + sc.shadePack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                                if (fres > 0.10f && lny < 0.14f) {
                                    const unsigned fa = std::min(5u, static_cast<unsigned>(fres * 5.4f + bd));
                                    if (fa > 0u) s = ((s * (16u - fa) + sc.rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                                }
                            }
                            if (lny < -0.18f && sc.causticGain > 0.05f) {
                                const unsigned c1 = unsigned((px * 3 + py * 2 + sc.causticPhaseI) >> 1) & 63u;
                                const unsigned c2 = unsigned((px * 2 - py * 3 - (sc.causticPhaseI >> 1)) >> 1) & 63u;
                                const unsigned cw = (unsigned(kCausticLut[c1]) * unsigned(kCausticLut[c2])) >> 4;
                                if (cw > 3u) {
                                    const unsigned ca = std::min(4u, static_cast<unsigned>(float(cw) * (-lny - 0.18f) * sc.causticGain * 0.45f + bd));
                                    if (ca > 0u) s = ((s * (16u - ca) + sc.causticPack * ca + 0x01004008u) >> 4) & 0x07E0F81Fu;
                                }
                            }
                            if (lny > 0.18f && (sc.bounceGain > 0.02f || (backFace && sssAmt > 0.32f))) {
                                const float effBounce = std::max(sc.bounceGain, (backFace && sssAmt > 0.32f) ? 0.44f : 0.0f);
                                const unsigned ba = std::min(5u, static_cast<unsigned>((lny - 0.18f) * 1.35f * effBounce * 5.2f + bd));
                                if (ba > 0u) s = ((s * (16u - ba) + sc.bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
                            }
                            // 4A Storybook Velvet specular: warm sp^8 capped cleanly at 5/16 (zero glossy plastic glare!)
                            if (specMul > 0.05f && lny < 0.32f) {
                                const float ndoth = lnx * sc.Hx + lny * sc.Hy + lnz * sc.Hz;
                                if (ndoth > 0.72f) {
                                    const float sp2 = ndoth * ndoth, sp4 = sp2 * sp2, sp8 = sp4 * sp4;
                                    const unsigned ga = std::min(5u, static_cast<unsigned>(clampf(sp8 * 1.30f * sc.specGain * specMul, 0.0f, 1.0f) * 5.0f + bd));
                                    if (ga > 0u) s = ((s * (16u - ga) + sc.specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                                }
                            }
                            if (invSilInk > 0.0f && lnz < silInkThresh) {
                                const float edgeT = (silInkThresh - lnz) * invSilInk;
                                const unsigned silA = std::min(14u, static_cast<unsigned>(edgeT * edgeT * 15.0f + bd));
                                if (silA > 0u) {
                                    const uint32_t ip = (lny < -0.35f) ? sc.inkTopPack : sc.inkBotPack;
                                    s = ((s * (16u - silA) + ip * silA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                                }
                            }
                        }
                        if (sc.fogA16 > 0u) s = ((s * (16u - sc.fogA16) + sc.fogPack * sc.fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                        const uint16_t outCol = uint16_t(s | (s >> 16));
                        if (alpha16 >= 16u) dstRow[px] = outCol;
                        else blendPixel(dstRow[px], outCol, alpha16);
                    }
                }
            } else if (entered) {
                break;
            }
            e0 -= dy12; e1 -= dy20; e2 -= dy01;
            u += duDx; v += dvDx; nx += dnxDx; ny += dnyDx; nz += dnzDx; aoVal += daoDx; wzVal += dwzDx;
        }
        e0Row += dx12; e1Row += dx20; e2Row += dx01;
        uRow += duDy; vRow += dvDy; nxRow += dnxDy; nyRow += dnyDy; nzRow += dnzDy; aoRow += daoDy; wzRow += dwzDy;
    }
}

static AQ_INLINE void rasterTri3D(uint16_t *p, const TriVert3D &aIn, const TriVert3D &bIn, const TriVert3D &cIn,
                                  const Shade3DCtx &sc, const TriShaderParams &sh,
                                  MicroZBuf *zBuf = nullptr, bool writeZ = true, int16_t zBias = 0,
                                  float silInkThresh = 0.0f) {
    if (sh.kind == TriShaderKind::TexFin && (sh.flags & 32u)) {
        rasterTri3DFastTexFin(p, aIn, bIn, cIn, sc, sh, zBuf, writeZ, zBias);
    } else if ((sh.kind == TriShaderKind::Peduncle && !(sh.flags & 16u)) ||
               (sh.kind == TriShaderKind::Pectoral && ((sh.flags & 64u) || !(sh.flags & 34u))) ||
               (sh.kind == TriShaderKind::Solid) ||
               (sh.kind == TriShaderKind::OctoArm)) {
        rasterTri3DFastGeom(p, aIn, bIn, cIn, sc, sh, zBuf, writeZ, zBias, silInkThresh);
    } else if ((sh.kind == TriShaderKind::BelugaFluke || sh.kind == TriShaderKind::TurtleWing ||
                sh.kind == TriShaderKind::TurtleHind || sh.kind == TriShaderKind::JellyTent ||
                sh.kind == TriShaderKind::AxoGill || sh.kind == TriShaderKind::AxoLeg ||
                sh.kind == TriShaderKind::AxoTail || sh.kind == TriShaderKind::SeahorsePart ||
                sh.kind == TriShaderKind::SeadragonPart) && (sh.flags & 64u)) {
        rasterTri3DFastSpecial(p, aIn, bIn, cIn, sc, sh, zBuf, writeZ, zBias);
    } else {
        rasterTri3DGeneral(p, aIn, bIn, cIn, sc, sh, zBuf, writeZ, zBias, silInkThresh);
    }
}

// Smooth Sub-Pixel Anti-Aliased Elliptical Eye/Cheek Helper (IRAM-resident -> zero 16 KB I-Cache misses!)
static AQ_IRAM __attribute__((noinline))
void drawSoftEyeEllipse(uint16_t *p, float ecx, float ecy, float erx, float ery,
                        uint16_t col, float maxAlpha16, MicroZBuf *zBuf = nullptr, int16_t zQ = 0) {
    if (maxAlpha16 < 0.5f || erx < 0.35f || ery < 0.35f) return;
    const int x0 = std::max(0, fastFloorI(ecx - erx - 1.0f));
    const int x1 = std::min(W - 1, fastCeilI(ecx + erx + 1.0f));
    const int y0 = std::max(27, fastFloorI(ecy - ery - 1.0f));
    const int y1 = std::min(H - 1, fastCeilI(ecy + ery + 1.0f));
    const float invRx = fastRecip(std::max(0.45f, erx));
    const float invRy = fastRecip(std::max(0.45f, ery));
    for (int py = y0; py <= y1; ++py) {
        const float dy = (float(py) - ecy) * invRy;
        const float dy2 = dy * dy;
        if (dy2 > 1.55f) continue;
        uint16_t *row = p + py * W;
        for (int px = x0; px <= x1; ++px) {
            const float dx = (float(px) - ecx) * invRx;
            const float r2 = dx * dx + dy2;
            if (r2 >= 1.45f) continue;
            if (zBuf && !zBuf->test(px, py, zQ, 96)) continue;
            const float cov = clampf((1.22f - r2) * 2.1f, 0.0f, 1.0f);
            const unsigned a = static_cast<unsigned>(cov * maxAlpha16 + 0.5f);
            if (a >= 16u) row[px] = col;
            else if (a > 0u) blendPixel(row[px], col, a);
        }
    }
}

// Shared Glossy Storybook Sclera Helper (IRAM-resident -> zero 16 KB I-Cache misses!)
static AQ_IRAM __attribute__((noinline))
void drawGlossyScleraEllipse(uint16_t *p, float ecx, float ecy, float erx, float ery,
                             uint16_t scleraCol, uint16_t lidShadeCol, float maxAlpha16,
                             MicroZBuf *zBuf = nullptr, int16_t zQ = 0) {
    if (maxAlpha16 < 0.5f || erx < 0.35f || ery < 0.35f) return;
    const int x0 = std::max(0, fastFloorI(ecx - erx - 1.0f));
    const int x1 = std::min(W - 1, fastCeilI(ecx + erx + 1.0f));
    const int y0 = std::max(27, fastFloorI(ecy - ery - 1.0f));
    const int y1 = std::min(H - 1, fastCeilI(ecy + ery + 1.0f));
    const float invRx = fastRecip(std::max(0.45f, erx));
    const float invRy = fastRecip(std::max(0.45f, ery));
    for (int py = y0; py <= y1; ++py) {
        const float dy = (float(py) - ecy) * invRy;
        const float dy2 = dy * dy;
        if (dy2 > 1.55f) continue;
        uint16_t *row = p + py * W;
        const unsigned lidA = (dy < -0.22f)
            ? static_cast<unsigned>(clampf((-dy - 0.22f) * (1.0f / 0.78f), 0.0f, 1.0f) * 5.0f + 0.5f)
            : 0u;
        const uint16_t rowCol = (lidA > 0u) ? lerp565Fast(scleraCol, lidShadeCol, lidA) : scleraCol;
        for (int px = x0; px <= x1; ++px) {
            const float dx = (float(px) - ecx) * invRx;
            const float r2 = dx * dx + dy2;
            if (r2 >= 1.45f) continue;
            if (zBuf && !zBuf->test(px, py, zQ, 96)) continue;
            const float cov = clampf((1.22f - r2) * 2.1f, 0.0f, 1.0f);
            const unsigned a = static_cast<unsigned>(cov * maxAlpha16 + 0.5f);
            if (a >= 16u) row[px] = rowCol;
            else if (a > 0u) blendPixel(row[px], rowCol, a);
        }
    }
}

// Shared Glossy Storybook Iris Helper (IRAM-resident -> zero 16 KB I-Cache misses!)
static AQ_IRAM __attribute__((noinline))
void drawGlossyIrisEllipse(uint16_t *p, float ecx, float ecy, float erx, float ery,
                           uint16_t irisCol, uint16_t bounceCol, uint16_t catchCol, float maxAlpha16,
                           MicroZBuf *zBuf = nullptr, int16_t zQ = 0) {
    if (maxAlpha16 < 0.5f || erx < 0.35f || ery < 0.35f) return;
    const int x0 = std::max(0, fastFloorI(ecx - erx - 1.0f));
    const int x1 = std::min(W - 1, fastCeilI(ecx + erx + 1.0f));
    const int y0 = std::max(27, fastFloorI(ecy - ery - 1.0f));
    const int y1 = std::min(H - 1, fastCeilI(ecy + ery + 1.0f));
    const float invRx = fastRecip(std::max(0.45f, erx));
    const float invRy = fastRecip(std::max(0.45f, ery));
    const bool smoothCatch = (erx >= 1.75f && ery >= 1.75f);
    const bool dualCatch   = (erx >= 2.15f && ery >= 2.15f);
    const bool showBounce  = (erx >= 1.45f && ery >= 1.45f);
    for (int py = y0; py <= y1; ++py) {
        const float dy = (float(py) - ecy) * invRy;
        const float dy2 = dy * dy;
        if (dy2 > 1.55f) continue;
        uint16_t *row = p + py * W;
        for (int px = x0; px <= x1; ++px) {
            const float dx = (float(px) - ecx) * invRx;
            const float r2 = dx * dx + dy2;
            if (r2 >= 1.45f) continue;
            if (zBuf && !zBuf->test(px, py, zQ, 96)) continue;
            const float cov = clampf((1.22f - r2) * 2.1f, 0.0f, 1.0f);
            const unsigned a = static_cast<unsigned>(cov * maxAlpha16 + 0.5f);
            if (a == 0u) continue;
            uint16_t c = irisCol;
            if (showBounce && dy > 0.18f && r2 < 0.88f) {
                const float bY = clampf((dy - 0.18f) * (1.0f / 0.65f), 0.0f, 1.0f);
                const float bR = clampf((0.88f - r2) * (1.0f / 0.45f), 0.0f, 1.0f);
                const unsigned ba = static_cast<unsigned>(bY * bR * 6.2f + 0.5f);
                if (ba > 0u) c = lerp565Fast(c, bounceCol, ba);
            }
            if (smoothCatch && r2 < 0.92f) {
                const float cdx = dx + 0.30f, cdy = dy + 0.32f;
                const float cd2 = cdx * cdx + cdy * cdy;
                if (cd2 < 0.17f) {
                    const unsigned ca = static_cast<unsigned>(clampf((0.17f - cd2) * (16.0f / 0.11f), 0.0f, 16.0f) + 0.5f);
                    if (ca > 0u) c = lerp565Fast(c, catchCol, ca);
                } else if (dualCatch) {
                    const float sdx = dx - 0.34f, sdy = dy - 0.32f;
                    const float sd2 = sdx * sdx + sdy * sdy;
                    if (sd2 < 0.075f) {
                        const unsigned sa = static_cast<unsigned>(clampf((0.075f - sd2) * (12.0f / 0.055f), 0.0f, 12.0f) + 0.5f);
                        if (sa > 0u) c = lerp565Fast(c, catchCol, sa);
                    }
                }
            }
            if (a >= 16u) row[px] = c;
            else blendPixel(row[px], c, a);
        }
    }
    if (!smoothCatch && maxAlpha16 >= 4.5f) {
        const unsigned ca = static_cast<unsigned>(clampf(maxAlpha16, 4.0f, 15.0f) + 0.5f);
        const int hxE = int(ecx - erx * 0.30f + 0.5f);
        const int hyE = int(ecy - ery * 0.30f + 0.5f);
        if (hxE >= 0 && hxE < W && hyE >= 27 && hyE < H && (!zBuf || zBuf->test(hxE, hyE, zQ, 96))) {
            blendPixel(p[hyE * W + hxE], catchCol, ca);
        }
    }
}

// Unified True 3D Sea-Turtle Rigid-Bone Wing-Flipper & Paired Horizontal Hind-Rudder Renderers!
// With MicroZBuf: drawn in ONE single pass per side with continuous depth-based AO (ZERO depthPass/backDim pop!).
__attribute__((noinline))
static void drawTurtleWingBlade3D(uint16_t *p, float cx, float cy, float ax, float by,
                                  float shLx, float shLy, float shLz, int side,
                                  const TurtleFlightKinematics &tk,
                                  float yawRad, float pitchRad, float rollRad,
                                  bool backDim, float perspStrength,
                                  const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                  const FishLighting *lit, int depthPass = 0,
                                  float czIn = 0.0f, float wingScaleIn = 0.0f,
                                  MicroZBuf *zBuf = nullptr) {
    if (!p) return;
    const float cz = (czIn > 0.01f) ? czIn : ax;
    const float wSc = (wingScaleIn > 0.01f) ? wingScaleIn : std::max(ax, by);
    const float invRef = 1.0f / std::max(4.0f, wSc);

    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const auto rotPx = [&](float bx, float by0, float bz, float &wx, float &wy, float &wz) {
        const float px = bx * cpitch + by0 * spitch;
        const float py = -bx * spitch + by0 * cpitch;
        const float yx = px * cyaw - bz * syaw;
        const float yz = px * syaw + bz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };
    const auto rotNrm = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
        const float px = lx * cpitch + ly * spitch;
        const float py = -lx * spitch + ly * cpitch;
        const float yx = px * cyaw - lz * syaw;
        const float yz = px * syaw + lz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };

    const Shade3DCtx sc = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(44, 62, 74), 0.42f);
    const uint16_t colMint    = applyTint(f3Rgb(154, 216, 138), rMap, gMap, bMap);
    const uint16_t colCream   = applyTint(f3Rgb(238, 246, 184), rMap, gMap, bMap);
    const uint16_t colVentral = applyTint(f3Rgb(206, 236, 166), rMap, gMap, bMap);
    const uint16_t colVentSh  = applyTint(f3Rgb(154, 204, 138), rMap, gMap, bMap);
    const uint16_t colSpot    = applyTint(f3Rgb(72, 152, 96), rMap, gMap, bMap);
    const uint16_t colTrail   = applyTint(f3Rgb(112, 182, 118), rMap, gMap, bMap);

    const float sp = tk.spread;
    const float sgn = float(side);
    const float shPx = shLx * ax;
    const float shPy = shLy * by;
    const float shPz = shLz * cz;

    const float L1 = 0.56f * sp * wSc;
    const float L2 = 0.88f * sp * wSc;
    const float upSmooth = smootherStep01((tk.elev - 0.05f) / 0.48f);
    const float downGlideBias = 1.0f - upSmooth;
    const float elev1 = clampf(tk.elev * 0.96f - 0.14f * downGlideBias, -0.88f, 0.72f);
    const float sweep1 = clampf(tk.sweep * 0.64f - 0.18f, -0.88f, 0.42f);
    // Graceful soaring sea-turtle scythe wingtip arch (high luminous V-catch on upstroke, graceful downward sweep in glide!)
    const float elev2 = clampf(elev1 - 0.16f * downGlideBias - tk.tipFlex * 0.22f + 0.04f * upSmooth, -1.04f, 0.68f);
    const float sweep2 = clampf(sweep1 - 0.54f - tk.tipFlex * 0.16f, -1.36f, 0.36f);

    const float ce1 = fastCos(elev1), se1 = fastSin(elev1);
    const float cs1 = fastCos(sweep1), ss1 = fastSin(sweep1);
    const float ce2 = fastCos(elev2), se2 = fastSin(elev2);
    const float cs2 = fastCos(sweep2), ss2 = fastSin(sweep2);

    const float ePx = shPx + L1 * (ce1 * ss1);
    const float ePy = shPy + L1 * (-se1);
    const float ePz = shPz + L1 * (sgn * ce1 * cs1);

    const float tPx = ePx + L2 * (ce2 * ss2);
    const float tPy = ePy + L2 * (-se2);
    const float tPz = ePz + L2 * (sgn * ce2 * cs2);

    const float pitchAlpha = clampf(tk.feather * 0.72f - 0.10f, -0.42f, 0.84f);
    const float cAlpha = fastCos(pitchAlpha), sAlpha = fastSin(pitchAlpha);

    const bool hdWing = (lit != nullptr && lit->hdShowcase);
    const bool liveSingleStrip = !hdWing;
    const int Ns = hdWing ? 5 : 3;
    const float invNsM1 = hdWing ? 0.25f : 0.50f;
    BodySkinCache *cache = getSkinCache();
    if (!cache) return;
    TriVert3D *const rowLead  = cache->meshScratch.wingRows[0];
    TriVert3D *const rowMid   = cache->meshScratch.wingRows[1];
    TriVert3D *const rowTrail = cache->meshScratch.wingRows[2];
    float stWz[5];
    float stTx[5], stTy[5];
    float sumEdx = 0.0f, sumEdy = 0.0f;

    for (int i = 0; i < Ns; ++i) {
        const float s = float(i) * invNsM1;
        const float omt = 1.0f - s;
        const float bx = omt * omt * shPx + 2.0f * omt * s * ePx + s * s * tPx;
        const float by0 = omt * omt * shPy + 2.0f * omt * s * ePy + s * s * tPy;
        const float bz = omt * omt * shPz + 2.0f * omt * s * ePz + s * s * tPz;

        float tx = 2.0f * omt * (ePx - shPx) + 2.0f * s * (tPx - ePx);
        float ty = 2.0f * omt * (ePy - shPy) + 2.0f * s * (tPy - ePy);
        float tz = 2.0f * omt * (ePz - shPz) + 2.0f * s * (tPz - ePz);
        const float tLen2 = tx * tx + ty * ty + tz * tz;
        if (tLen2 > 1e-8f) { const float iL = invSqrtFast(tLen2); tx *= iL; ty *= iL; tz *= iL; }
        else { tx = 0.0f; ty = 0.0f; tz = sgn; }

        const float swS = sweep1 * omt + sweep2 * s;
        const float rCx = fastCos(swS), rCz = -sgn * fastSin(swS);
        const float dotRT = rCx * tx + rCz * tz;
        float c0x = rCx - dotRT * tx;
        float c0y = -dotRT * ty;
        float c0z = rCz - dotRT * tz;
        const float cLen2 = c0x * c0x + c0y * c0y + c0z * c0z;
        if (cLen2 > 1e-8f) { const float iC = invSqrtFast(cLen2); c0x *= iC; c0y *= iC; c0z *= iC; }
        else { c0x = 1.0f; c0y = 0.0f; c0z = 0.0f; }

        float n0x = sgn * (c0y * tz - c0z * ty);
        float n0y = sgn * (c0z * tx - c0x * tz);
        float n0z = sgn * (c0x * ty - c0y * tx);
        const float nLen2 = n0x * n0x + n0y * n0y + n0z * n0z;
        if (nLen2 > 1e-8f) { const float iN = invSqrtFast(nLen2); n0x *= iN; n0y *= iN; n0z *= iN; }

        const float chX = c0x * cAlpha + n0x * sAlpha;
        const float chY = c0y * cAlpha + n0y * sAlpha;
        const float chZ = c0z * cAlpha + n0z * sAlpha;
        const float nmX = -c0x * sAlpha + n0x * cAlpha;
        const float nmY = -c0y * sAlpha + n0y * cAlpha;
        const float nmZ = -c0z * sAlpha + n0z * cAlpha;

        const float halfW = (0.37f + 0.22f * fastSin(s * 2.45f)) * (1.0f - 0.35f * s * s) * (0.82f + 0.18f * sp) * wSc;
        const float vVals[3] = {1.0f, 0.0f, -1.0f};
        TriVert3D *targets[3] = {&rowLead[i], &rowMid[i], &rowTrail[i]};

        for (int k = 0; k < 3; ++k) {
            const float vv = vVals[k];
            const float camber = (k == 1) ? (0.07f * (1.0f - 0.40f * s) * wSc) : 0.0f;
            const float vx = bx + chX * (vv * halfW) + nmX * camber;
            const float vy = by0 + chY * (vv * halfW) + nmY * camber;
            const float vz = bz + chZ * (vv * halfW) + nmZ * camber;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotPx(vx, vy, vz, wx, wy, wz);
            const float wzN = wz * invRef;
            const float persp = clampf(fastRecip(1.0f - wzN * perspStrength), 0.84f, 1.20f);
            if (k == 1) stWz[i] = wzN;

            // Continuous depth-based ambient shading + plush shoulder contact AO under carapace rim!
            const float rootAo = (1.0f - s) * (1.0f - s) * 0.28f;
            const float smoothAo = zBuf
                ? (clampf(0.08f - wzN * 0.10f, 0.0f, 0.22f) + rootAo)
                : ((backDim ? 0.16f : 0.0f) + rootAo);

            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotNrm(nmX + chX * (vv * 0.44f), nmY + chY * (vv * 0.44f), nmZ + chZ * (vv * 0.44f), wnx, wny, wnz);
            targets[k]->sx = cx + wx * persp;
            targets[k]->sy = cy + wy * persp;
            targets[k]->u = s;
            targets[k]->v = vv;
            targets[k]->nx = wnx;
            targets[k]->ny = wny;
            targets[k]->nz = wnz;
            targets[k]->ao = smoothAo + (k == 2 ? 0.07f : 0.0f);
            targets[k]->wz = wz;
        }
        float stzTmp = 0.0f;
        rotNrm(tx, ty, tz, stTx[i], stTy[i], stzTmp);
        sumEdx += (rowLead[i].sx - rowTrail[i].sx);
        sumEdy += (rowLead[i].sy - rowTrail[i].sy);
    }

    float refChX = sumEdx, refChY = sumEdy;
    if (refChX * refChX + refChY * refChY < 1.0f) { refChX = 0.0f; refChY = -1.0f; }
    for (int i = 0; i < Ns; ++i) {
        const float s = float(i) * invNsM1;
        const float edx = rowLead[i].sx - rowTrail[i].sx;
        const float edy = rowLead[i].sy - rowTrail[i].sy;
        const float sLen2 = stTx[i] * stTx[i] + stTy[i] * stTy[i];
        const float invSL = (sLen2 > 0.0025f) ? invSqrtFast(sLen2) : 0.0f;
        float pxN = (invSL > 0.0f) ? (-stTy[i] * invSL) : 0.0f;
        float pyN = (invSL > 0.0f) ? (stTx[i] * invSL) : -1.0f;
        if (pxN * refChX + pyN * refChY < 0.0f) { pxN = -pxN; pyN = -pyN; }
        const float perpW = fabsf(edx * pxN + edy * pyN);
        const float featherShrink = 1.0f - 0.16f * clampf(tk.feather, 0.0f, 1.0f);
        const float minW = std::max(4.0f, (6.4f - s * 1.6f) * featherShrink * (by / 9.4f));
        if (perpW < minW) {
            const float halfMin = minW * 0.5f;
            rowLead[i].sx = rowMid[i].sx + pxN * halfMin;
            rowLead[i].sy = rowMid[i].sy + pyN * halfMin;
            rowTrail[i].sx = rowMid[i].sx - pxN * halfMin;
            rowTrail[i].sy = rowMid[i].sy - pyN * halfMin;
        }
    }

    int order[4] = {0, 1, 2, 3};
    float segZ[4];
    const int nSeg = Ns - 1;
    for (int i = 0; i < nSeg; ++i) segZ[i] = 0.5f * (stWz[i] + stWz[i + 1]);
    for (int a = 1; a < nSeg; ++a) {
        const int key = order[a];
        const float kz = segZ[key];
        int b = a - 1;
        while (b >= 0 && segZ[order[b]] > kz) { order[b + 1] = order[b]; --b; }
        order[b + 1] = key;
    }

    TriShaderParams wingSh{};
    wingSh.kind = TriShaderKind::TurtleWing;
    wingSh.colA = colMint;
    wingSh.colB = colCream;
    wingSh.colC = colVentral;
    wingSh.colD = colVentSh;
    wingSh.colE = colSpot;
    wingSh.colF = colTrail;
    wingSh.flags = hdWing ? 0u : 64u;

    for (int oi = 0; oi < nSeg; ++oi) {
        const int i = order[oi];
        if (!zBuf) {
            if (depthPass < 0 && segZ[i] >= -0.02f) continue;
            if (depthPass > 0 && segZ[i] < -0.02f) continue;
        }
        if (liveSingleStrip) {
            rasterTri3D(p, rowLead[i], rowLead[i + 1], rowTrail[i + 1], sc, wingSh, zBuf, true, 16);
            rasterTri3D(p, rowLead[i], rowTrail[i + 1], rowTrail[i], sc, wingSh, zBuf, true, 16);
        } else {
            rasterTri3D(p, rowLead[i], rowLead[i + 1], rowMid[i + 1], sc, wingSh, zBuf, true, 16);
            rasterTri3D(p, rowLead[i], rowMid[i + 1], rowMid[i], sc, wingSh, zBuf, true, 16);
            rasterTri3D(p, rowMid[i], rowMid[i + 1], rowTrail[i + 1], sc, wingSh, zBuf, true, 16);
            rasterTri3D(p, rowMid[i], rowTrail[i + 1], rowTrail[i], sc, wingSh, zBuf, true, 16);
        }
    }
}

__attribute__((noinline))
static void drawTurtleHindPaddle3D(uint16_t *p, float cx, float cy, float ax, float by,
                                   float hipLx, float hipLy, float hipLz, int side,
                                   const TurtleFlightKinematics &tk,
                                   float yawRad, float pitchRad, float rollRad,
                                   bool backDim, float perspStrength,
                                   const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                   const FishLighting *lit, int depthPass = 0,
                                   float czIn = 0.0f, float wingScaleIn = 0.0f,
                                   MicroZBuf *zBuf = nullptr) {
    if (!p) return;
    const float cz = (czIn > 0.01f) ? czIn : ax;
    const float wSc = (wingScaleIn > 0.01f) ? wingScaleIn : std::max(ax, by);
    const float invRef = 1.0f / std::max(4.0f, wSc);

    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const auto rotPx = [&](float bx, float by0, float bz, float &wx, float &wy, float &wz) {
        const float px = bx * cpitch + by0 * spitch;
        const float py = -bx * spitch + by0 * cpitch;
        const float yx = px * cyaw - bz * syaw;
        const float yz = px * syaw + bz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };
    const auto rotNrm = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
        const float px = lx * cpitch + ly * spitch;
        const float py = -lx * spitch + ly * cpitch;
        const float yx = px * cyaw - lz * syaw;
        const float yz = px * syaw + lz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };

    const Shade3DCtx sc = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(44, 62, 74), 0.32f);
    const uint16_t colMint  = applyTint(f3Rgb(136, 204, 128), rMap, gMap, bMap);
    const uint16_t colCream = applyTint(f3Rgb(226, 240, 174), rMap, gMap, bMap);
    const uint16_t colSpot  = applyTint(f3Rgb(72, 150, 96), rMap, gMap, bMap);

    const float sgn = float(side);
    const float sp = tk.spread;
    const float hp = tk.hindPitch;
    const float hw = tk.hindWave;
    const float hPx = hipLx * ax;
    const float hPy = hipLy * by;
    const float hPz = hipLz * cz;

    const float tPx = hPx - (0.58f * sp) * wSc;
    const float tPy = hPy + (0.04f + hp * 0.24f + hw * 0.14f) * wSc;
    const float tPz = hPz + sgn * (0.34f * sp) * wSc;
    const float mPx = 0.5f * (hPx + tPx);
    const float mPy = 0.5f * (hPy + tPy) + hw * 0.06f * wSc;
    const float mPz = 0.5f * (hPz + tPz) + sgn * (0.07f * sp) * wSc;

    const bool hdHind = (lit != nullptr && lit->hdShowcase);
    const int Nh = (!hdHind && lit != nullptr && lit->depthZ < 0.55f) ? 2 : 3;
    const float invNhM1 = (Nh == 2) ? 1.0f : 0.5f;
    BodySkinCache *cache = getSkinCache();
    if (!cache) return;
    TriVert3D *const rowTop = cache->meshScratch.hindRows[0];
    TriVert3D *const rowBot = cache->meshScratch.hindRows[1];
    float stWz[3];
    float stTx[3], stTy[3];
    float sumEdx = 0.0f, sumEdy = 0.0f;

    for (int i = 0; i < Nh; ++i) {
        const float s = float(i) * invNhM1;
        const float omt = 1.0f - s;
        const float bx = omt * omt * hPx + 2.0f * omt * s * mPx + s * s * tPx;
        const float by0 = omt * omt * hPy + 2.0f * omt * s * mPy + s * s * tPy;
        const float bz = omt * omt * hPz + 2.0f * omt * s * mPz + s * s * tPz;

        float tx = 2.0f * omt * (mPx - hPx) + 2.0f * s * (tPx - mPx);
        float ty = 2.0f * omt * (mPy - hPy) + 2.0f * s * (tPy - mPy);
        float tz = 2.0f * omt * (mPz - hPz) + 2.0f * s * (tPz - mPz);
        const float tL2 = tx * tx + ty * ty + tz * tz;
        if (tL2 > 1e-8f) { const float iL = invSqrtFast(tL2); tx *= iL; ty *= iL; tz *= iL; }
        else { tx = -1.0f; ty = 0.0f; tz = 0.0f; }

        const float chX = 0.0f, chY = 0.34f, chZ = sgn * 0.94f;
        const float nmX = -0.18f, nmY = -0.92f, nmZ = sgn * 0.34f;
        const float halfW = (0.18f + 0.18f * fastSin(s * 2.25f)) * (0.82f + 0.18f * sp) * wSc;

        float wxC = 0.0f, wyC = 0.0f, wzC = 0.0f;
        rotPx(bx, by0, bz, wxC, wyC, wzC);
        stWz[i] = wzC * invRef;
        float stzTmp = 0.0f;
        rotNrm(tx, ty, tz, stTx[i], stTy[i], stzTmp);

        for (int k = 0; k < 2; ++k) {
            const float vv = (k == 0) ? 1.0f : -1.0f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotPx(bx + chX * (vv * halfW), by0 + chY * (vv * halfW), bz + chZ * (vv * halfW), wx, wy, wz);
            const float wzN = wz * invRef;
            const float persp = clampf(fastRecip(1.0f - wzN * perspStrength), 0.84f, 1.20f);
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotNrm(nmX + chX * (vv * 0.28f), nmY + chY * (vv * 0.28f), nmZ + chZ * (vv * 0.28f), wnx, wny, wnz);
            const float smoothAo = zBuf
                ? (clampf(0.10f - wzN * 0.10f, 0.0f, 0.24f) + (1.0f - s) * 0.08f)
                : ((backDim ? 0.18f : 0.04f) + (1.0f - s) * 0.10f);
            TriVert3D &tv = (k == 0) ? rowTop[i] : rowBot[i];
            tv = {cx + wx * persp, cy + wy * persp, s, vv, wnx, wny, wnz, smoothAo, wz};
        }
        sumEdx += (rowTop[i].sx - rowBot[i].sx);
        sumEdy += (rowTop[i].sy - rowBot[i].sy);
    }

    float refChX = sumEdx, refChY = sumEdy;
    if (refChX * refChX + refChY * refChY < 1.0f) { refChX = 0.0f; refChY = -1.0f; }
    for (int i = 0; i < Nh; ++i) {
        const float s = float(i) * invNhM1;
        const float edx = rowTop[i].sx - rowBot[i].sx;
        const float edy = rowTop[i].sy - rowBot[i].sy;
        const float sLen2 = stTx[i] * stTx[i] + stTy[i] * stTy[i];
        const float invSL = (sLen2 > 0.0025f) ? invSqrtFast(sLen2) : 0.0f;
        float pxN = (invSL > 0.0f) ? (-stTy[i] * invSL) : 0.0f;
        float pyN = (invSL > 0.0f) ? (stTx[i] * invSL) : -1.0f;
        if (pxN * refChX + pyN * refChY < 0.0f) { pxN = -pxN; pyN = -pyN; }
        const float perpW = fabsf(edx * pxN + edy * pyN);
        const float minW = std::max(3.2f, (4.6f - s * 1.1f) * (by / 9.2f));
        if (perpW < minW) {
            const float midX = 0.5f * (rowTop[i].sx + rowBot[i].sx);
            const float midY = 0.5f * (rowTop[i].sy + rowBot[i].sy);
            const float halfMin = minW * 0.5f;
            rowTop[i].sx = midX + pxN * halfMin;
            rowTop[i].sy = midY + pyN * halfMin;
            rowBot[i].sx = midX - pxN * halfMin;
            rowBot[i].sy = midY - pyN * halfMin;
        }
    }

    TriShaderParams hindSh{};
    hindSh.kind = TriShaderKind::TurtleHind;
    hindSh.colA = colMint;
    hindSh.colB = colCream;
    hindSh.colC = colSpot;
    hindSh.flags = (lit != nullptr && lit->hdShowcase) ? 0u : 64u;

    for (int i = 0; i < Nh - 1; ++i) {
        if (!zBuf) {
            const float sz = 0.5f * (stWz[i] + stWz[i + 1]);
            if (depthPass < 0 && sz >= -0.02f) continue;
            if (depthPass > 0 && sz < -0.02f) continue;
        }
        rasterTri3D(p, rowTop[i], rowTop[i + 1], rowBot[i + 1], sc, hindSh, zBuf, true, 0);
        rasterTri3D(p, rowTop[i], rowBot[i + 1], rowBot[i], sc, hindSh, zBuf, true, 0);
    }
}

static inline uint16_t crayonGrain(uint16_t base, int x, int y, int amp = 1) {
    const unsigned h = ((unsigned(x) * 73u + unsigned(y) * 139u) ^ (unsigned(x) * 29u + unsigned(y) * 11u)) & 15u;
    if (h < 3u) return lerp565Fast(base, f3Rgb(255, 252, 236), unsigned(amp));
    if (h > 13u) return lerp565Fast(base, f3Rgb(44, 54, 82), unsigned(amp));
    return base;
}

static inline uint32_t packFinTexel(uint16_t col, unsigned a4, bool isInk, float pleatVal) {
    if (a4 < 3u) return 0u;
    const unsigned aClamped = (a4 > 15u) ? 15u : a4;
    const uint32_t pleatQ = static_cast<uint32_t>(std::max(0, std::min(255, int(pleatVal * 127.0f) + 128)));
    return uint32_t(col) | (aClamped << 16) | (isInk ? (1u << 20) : 0u) | (pleatQ << 21);
}

// 1-Time In-Place Soft Outer AA Fringe + Halo-Free 1px Color/Pleat Border Dilation (0 extra RAM/stack!)
// Ensures 2x2 bilinear TexFin sampling produces smooth anti-aliased edges with ZERO black transparent fringe!
__attribute__((noinline))
static void dilateFinBorderColors(uint32_t *tex, int w, int h, bool protectLeftRoot = false, bool protectTopRoot = false) {
    constexpr uint32_t kOrigMask = 1u << 29;
    constexpr uint32_t kAlphaMask = 1u << 30;
    constexpr uint32_t kKeepColPleat = 0x1FE0FFFFu; // Bits 0..15 RGB565 + Bits 21..28 pleatQ
    const int n = w * h;
    for (int i = 0; i < n; ++i) {
        if ((tex[i] & 0xF0000u) != 0u) tex[i] |= kOrigMask;
    }
    // Pass 1: 1-texel soft outer AA fringe adjacent to originally opaque texels
    static constexpr int dx4[4] = {-1, 1, 0, 0};
    static constexpr int dy4[4] = {0, 0, -1, 1};
    for (int y = 0; y < h; ++y) {
        if (protectTopRoot && y == 0) continue;
        for (int x = 0; x < w; ++x) {
            if (protectLeftRoot && x == 0) continue;
            const int idx = y * w + x;
            if ((tex[idx] & kOrigMask) != 0u) continue;
            int cnt = 0, inkCnt = 0;
            uint32_t bestNonInk = 0u, bestAny = 0u;
            for (int k = 0; k < 4; ++k) {
                const int nx = x + dx4[k], ny = y + dy4[k];
                if (unsigned(nx) >= unsigned(w) || unsigned(ny) >= unsigned(h)) continue;
                const uint32_t nt = tex[ny * w + nx];
                if ((nt & kOrigMask) != 0u) {
                    ++cnt;
                    if (!bestAny) bestAny = nt;
                    if (((nt >> 20) & 1u) != 0u) ++inkCnt;
                    else if (!bestNonInk) bestNonInk = nt;
                }
            }
            if (cnt > 0) {
                const uint32_t src = bestNonInk ? bestNonInk : bestAny;
                const unsigned aFringe = (cnt >= 3) ? 7u : (cnt == 2 ? 5u : 3u);
                const bool inheritInk = (inkCnt * 2 >= cnt);
                tex[idx] = (src & kKeepColPleat) | (aFringe << 16) | (inheritInk ? (1u << 20) : 0u);
            }
        }
    }
    for (int i = 0; i < n; ++i) {
        if ((tex[i] & 0xF0000u) != 0u) tex[i] |= kAlphaMask;
    }
    // Pass 2: 1-texel pure color+pleat dilation (alpha=0, ink=0) into 8-connected transparent neighbors
    static constexpr int dx8[8] = {-1, 1, 0, 0, -1, 1, -1, 1};
    static constexpr int dy8[8] = {0, 0, -1, 1, -1, -1, 1, 1};
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int idx = y * w + x;
            if ((tex[idx] & kAlphaMask) != 0u) continue;
            uint32_t bestNonInk = 0u, bestAny = 0u;
            for (int k = 0; k < 8; ++k) {
                const int nx = x + dx8[k], ny = y + dy8[k];
                if (unsigned(nx) >= unsigned(w) || unsigned(ny) >= unsigned(h)) continue;
                const uint32_t nt = tex[ny * w + nx];
                if ((nt & kAlphaMask) != 0u) {
                    if (!bestAny) bestAny = nt;
                    if (((nt >> 20) & 1u) == 0u) { bestNonInk = nt; break; }
                }
            }
            const uint32_t src = bestNonInk ? bestNonInk : bestAny;
            if (src) tex[idx] = src & kKeepColPleat;
        }
    }
    for (int i = 0; i < n; ++i) tex[i] &= ~(kOrigMask | kAlphaMask);
}

// Bake Pure Procedural HD 96x96 3D Body Skins + HD 64x64 UV Tails + HD 64x32 Dorsal & Anal Fins into OPI PSRAM!
// All 16 bilateral species (0..9, 11..13, 18..20) render at native HD atlas resolution with zero sprite-extraction blemishes!
static void ensureBodySkin(unsigned id) {
    ensureNzLut();
    const int slot = skinSlot(id);
    BodySkinCache *cache = getSkinCache();
    if (slot < 0 || !cache || cache->ready[slot] || !FrontSpecs[id].enabled) return;
    cache->ready[slot] = true;

    const auto &spMeta = species[id];
    uint16_t *dstSkin = cache->skin[slot];
    const uint16_t fallback = spMeta.body;

    // ===============================================================================================
    // 1. Pure Procedural HD 96x96 Seamless Storybook Body Skins (0 sprite blotches, 0 pole seams!)
    // ===============================================================================================
    for (int ty = 0; ty < SkinH; ++ty) {
        const float vf = (float(ty) + 0.5f) / float(SkinH);
        for (int tx = 0; tx < SkinW; ++tx) {
            const float uf = (float(tx) + 0.5f) / float(SkinW);
            uint16_t col = fallback;
            if (id == 20) {
                // Pure warm milk-ivory crown & dreamy pastel baby-sky-blue belly matching beluga.png!
                const uint16_t ivoryTop  = f3Rgb(255, 253, 244);
                const uint16_t snowMid   = f3Rgb(248, 252, 255);
                const uint16_t iceBelly  = f3Rgb(186, 224, 246);
                const uint16_t iceDeep   = f3Rgb(162, 206, 238);
                if (vf < 0.58f) {
                    const float t = clampf((vf / 0.58f) * (1.0f - 0.34f * uf), 0.0f, 1.0f);
                    col = lerp565Fast(ivoryTop, snowMid, static_cast<unsigned>(t * 16.0f + 0.5f));
                } else if (vf < 0.84f) {
                    const float t = clampf((vf - 0.58f) / 0.26f, 0.0f, 1.0f);
                    col = lerp565Fast(snowMid, iceBelly, static_cast<unsigned>(t * 16.0f + 0.5f));
                } else {
                    const float t = clampf((vf - 0.84f) / 0.16f, 0.0f, 1.0f);
                    col = lerp565Fast(iceBelly, iceDeep, static_cast<unsigned>(t * 16.0f + 0.5f));
                }
            } else if (id == 0) {
                // #0 Goldfish: luminous deep tangerine -> marigold gold -> warm honey-cream belly + crisp curved scale crescents!
                const uint16_t tangTop  = f3Rgb(252, 102, 24);
                const uint16_t goldMid  = f3Rgb(255, 146, 38);
                const uint16_t honeyBot = f3Rgb(255, 218, 134);
                const uint16_t scaleHi  = f3Rgb(255, 198, 92);
                const uint16_t scaleSh  = f3Rgb(218, 76, 22);
                if (vf < 0.56f) {
                    col = lerp565Fast(tangTop, goldMid, static_cast<unsigned>((vf / 0.56f) * 16.0f));
                } else {
                    const float bt = clampf((vf - 0.56f) / 0.44f, 0.0f, 1.0f);
                    col = lerp565Fast(goldMid, honeyBot, static_cast<unsigned>(bt * bt * 15.0f));
                }
                // Warm sunlit forehead glow matching goldfish.png
                if (uf > 0.68f && vf < 0.52f) {
                    const float ft = clampf((uf - 0.68f) * 3.2f * (1.0f - vf * 1.4f), 0.0f, 1.0f);
                    col = lerp565Fast(col, f3Rgb(255, 178, 72), static_cast<unsigned>(ft * 7.0f));
                }
                // Crisp staggered curved storybook scale crescents across mid-rear flank (spotless cheek!)
                if (uf > 0.08f && uf < 0.66f && vf > 0.18f && vf < 0.78f) {
                    const float gy = vf * 8.4f;
                    const int rowI = int(gy);
                    const float gx = uf * 7.8f + ((rowI & 1) ? 0.5f : 0.0f);
                    const float du = (gx - floorf(gx)) - 0.5f;
                    const float dv = (gy - float(rowI)) - 0.5f;
                    const float r = sqrtf(du * du + dv * dv);
                    if (du < 0.12f && r > 0.28f && r < 0.42f) {
                        col = (r < 0.35f) ? lerp565Fast(col, scaleHi, 9u) : lerp565Fast(col, scaleSh, 8u);
                    }
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 1) {
                // #1 Blue Tang: vibrant royal cobalt + razor-crisp black painter's palette + smooth sunny yellow rear wedge!
                const uint16_t royalTop = f3Rgb(44, 136, 254);
                const uint16_t royalMid = f3Rgb(24, 102, 240);
                const uint16_t royalBot = f3Rgb(18, 76, 208);
                const uint16_t palBlack = f3Rgb(24, 30, 44);
                const uint16_t tailYel  = f3Rgb(255, 224, 42);
                const float grad = clampf(vf * 1.25f, 0.0f, 1.0f);
                col = (grad < 0.5f)
                    ? lerp565Fast(royalTop, royalMid, static_cast<unsigned>(grad * 32.0f))
                    : lerp565Fast(royalMid, royalBot, static_cast<unsigned>((grad - 0.5f) * 32.0f));
                const float duO = (uf - 0.46f) * (1.0f / 0.22f);
                const float dvO = (vf - 0.40f) * (1.0f / 0.13f);
                const float inBlueOval = duO * duO + dvO * dvO;
                const float topCurve = 0.14f + 0.16f * (uf - 0.44f) * (uf - 0.44f) * 3.0f;
                const float botCurve = 0.63f - 0.15f * (uf - 0.40f) * (uf - 0.40f) * 2.4f;
                const bool inPalette = (uf >= 0.04f && uf <= 0.78f) && (vf >= topCurve && vf <= botCurve) &&
                                       (uf < 0.62f || vf < 0.35f + (0.78f - uf) * 1.55f);
                if (inPalette && inBlueOval > 1.0f) {
                    col = palBlack;
                } else if (inBlueOval <= 1.0f) {
                    col = lerp565Fast(royalMid, royalTop, 11u);
                }
                // Wider seamless sunny-yellow caudal wedge bridging cleanly into yellow tail!
                const float yelHalf = 0.34f - uf * 2.1f;
                if (uf < 0.15f && fabsf(vf - 0.50f) < yelHalf) {
                    const float eY = fabsf(vf - 0.50f) / std::max(0.02f, yelHalf);
                    col = (eY > 0.82f) ? palBlack : tailYel;
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 2) {
                // #2 Betta: soft luminous orchid-lavender torpedo with bold sky-blue 'x' cross-stars matching betta.png!
                const uint16_t orchTop = f3Rgb(206, 152, 242);
                const uint16_t orchMid = f3Rgb(218, 166, 246);
                const uint16_t orchBot = f3Rgb(234, 184, 248);
                const uint16_t starSky = f3Rgb(88, 186, 255);
                col = (vf < 0.52f)
                    ? lerp565Fast(orchTop, orchMid, static_cast<unsigned>((vf / 0.52f) * 16.0f))
                    : lerp565Fast(orchMid, orchBot, static_cast<unsigned>(((vf - 0.52f) / 0.48f) * 16.0f));
                // Crisp tilted sky-blue cross-stars ('x') scattered across flank matching betta.png!
                if (uf > 0.10f && uf < 0.78f && vf > 0.18f && vf < 0.80f) {
                    static constexpr float bStars[5][2] = {
                        {0.18f, 0.50f}, {0.34f, 0.64f}, {0.46f, 0.42f}, {0.62f, 0.30f}, {0.66f, 0.66f},
                    };
                    for (int k = 0; k < 5; ++k) {
                        const float du = uf - bStars[k][0];
                        const float dv = vf - bStars[k][1];
                        const float d1 = fabsf(du + dv);
                        const float d2 = fabsf(du - dv);
                        if ((fabsf(du) < 0.056f && fabsf(dv) < 0.056f) && (d1 < 0.024f || d2 < 0.024f)) {
                            col = lerp565Fast(col, starSky, 14u);
                            break;
                        }
                    }
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 3) {
                // #3 Clownfish: glossy vermilion-orange + 3 razor-crisp curved charcoal-bordered Nemo white bands (0 gray speckles!)
                const uint16_t nemTop  = f3Rgb(252, 98, 32);
                const uint16_t nemMid  = f3Rgb(255, 128, 48);
                const uint16_t nemBot  = f3Rgb(255, 182, 114);
                const uint16_t bandWh  = f3Rgb(255, 252, 246);
                const uint16_t bandInk = f3Rgb(34, 42, 68);
                if (vf < 0.58f) {
                    col = lerp565Fast(nemTop, nemMid, static_cast<unsigned>((vf / 0.58f) * 16.0f));
                } else {
                    col = lerp565Fast(nemMid, nemBot, static_cast<unsigned>(((vf - 0.58f) / 0.42f) * 14.0f));
                }
                const float vC = vf - 0.50f;
                // Band 1: head collar (u ~ 0.72), Band 2: bold mid-body with gentle forward bulge (u ~ 0.43), Band 3: rear peduncle (u ~ 0.13)
                const float dHead = fabsf(uf - (0.72f - 0.10f * vC * vC));
                const float midBulge = (0.045f * std::max(0.0f, 1.0f - vC * vC * 12.0f));
                const float dMid  = fabsf(uf - (0.43f + midBulge - 0.05f * vC * vC));
                const float dRear = fabsf(uf - (0.13f + 0.06f * vC * vC));
                const auto applyBand = [&](float dist, float halfW, float inkW) {
                    if (dist < halfW) {
                        col = bandWh;
                    } else if (dist < halfW + inkW) {
                        const float tI = (dist - halfW) / inkW;
                        col = (tI > 0.72f) ? lerp565Fast(bandInk, col, 7u) : bandInk;
                    }
                };
                applyBand(dHead, 0.050f, 0.024f);
                applyBand(dMid,  0.064f, 0.025f);
                applyBand(dRear, 0.042f, 0.022f);
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 4) {
                // #4 Pearl Gourami: lush rose-pink -> lilac-blush -> warm apricot-pearl + fine delicate pearl filigree (0 rear cross!)
                const uint16_t roseTop   = f3Rgb(242, 138, 174);
                const uint16_t lilacMid  = f3Rgb(224, 166, 206);
                const uint16_t peachBot  = f3Rgb(255, 208, 182);
                const uint16_t stripeInk = f3Rgb(118, 86, 122);
                const uint16_t pearlCore = f3Rgb(255, 253, 250);
                const uint16_t pearlRim  = f3Rgb(255, 224, 234);
                if (vf < 0.50f) {
                    col = lerp565Fast(roseTop, lilacMid, static_cast<unsigned>(vf * 32.0f));
                } else {
                    const float t = clampf((vf - 0.50f) * 2.0f + (uf - 0.45f) * 0.30f, 0.0f, 1.0f);
                    col = lerp565Fast(lilacMid, peachBot, static_cast<unsigned>(t * 16.0f));
                }
                // Delicate rose-plum lateral line fading cleanly before BOTH rear pole (uf<0.18 -> ZERO -90 deg dark cross!) & snout
                if (uf > 0.16f && uf < 0.78f) {
                    const float stripeY = 0.49f - 0.03f * uf;
                    const float endFade = clampf((uf - 0.16f) * 6.5f, 0.0f, 1.0f) * clampf((0.78f - uf) * 7.5f, 0.0f, 1.0f);
                    const float stripeW = 0.026f * endFade;
                    if (fabsf(vf - stripeY) < stripeW) {
                        const float eT = 1.0f - fabsf(vf - stripeY) / std::max(0.004f, stripeW);
                        col = lerp565Fast(col, stripeInk, static_cast<unsigned>(eT * 11.0f));
                    }
                }
                // Fine shimmering storybook pearl-lace filigree mosaic (crisp jewel contrast even at 1x live scale!)
                if (uf > 0.08f && uf < 0.78f && vf > 0.12f && vf < 0.88f) {
                    const float gy = vf * 9.0f;
                    const int rowI = int(gy);
                    const float gx = uf * 11.8f + ((rowI & 1) ? 0.5f : 0.0f);
                    const float du = (gx - floorf(gx)) - 0.5f;
                    const float dv = (gy - float(rowI)) - 0.5f;
                    const float d2 = du * du + dv * dv;
                    if (d2 < 0.125f) {
                        col = (d2 < 0.058f) ? lerp565Fast(col, pearlCore, 15u) : lerp565Fast(col, pearlRim, 10u);
                    }
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 5) {
                // #5 Fancy Guppy: sparkling turquoise-mint -> pearlescent ice-lavender torpedo + sunlit cream cheek matching guppy.png!
                const uint16_t aquaTop = f3Rgb(88, 224, 222);
                const uint16_t mintMid = f3Rgb(152, 238, 234);
                const uint16_t perlBot = f3Rgb(234, 238, 248);
                const uint16_t creamFc = f3Rgb(255, 244, 222);
                const uint16_t spkGlow = f3Rgb(255, 252, 214);
                if (vf < 0.46f) {
                    col = lerp565Fast(aquaTop, mintMid, static_cast<unsigned>((vf / 0.46f) * 16.0f));
                } else {
                    col = lerp565Fast(mintMid, perlBot, static_cast<unsigned>(((vf - 0.46f) / 0.54f) * 16.0f));
                }
                // Warm creamy pastel face cheek (uf > 0.66) matching guppy.png
                if (uf > 0.64f && vf > 0.24f) {
                    const float fc = clampf((uf - 0.64f) * 3.6f, 0.0f, 1.0f) * clampf((vf - 0.24f) * 3.0f, 0.0f, 1.0f);
                    col = lerp565Fast(col, creamFc, static_cast<unsigned>(fc * 13.0f));
                }
                // Sparkling pale-gold & pearl-white scale glints along sleek mid-flank!
                if (uf > 0.06f && uf < 0.64f && vf > 0.16f && vf < 0.74f) {
                    const float gx = uf * 10.5f, gy = vf * 4.8f;
                    const int ri = int(gy);
                    const float sx = gx + ((ri & 1) ? 0.5f : 0.0f);
                    const float du = (sx - floorf(sx)) - 0.5f;
                    const float dv = (gy - float(ri)) - 0.5f;
                    if (du * du + dv * dv < 0.078f) col = lerp565Fast(col, spkGlow, 10u);
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 6) {
                // #6 Congo Puffer: bright apple-lime ball + soft butter-cream belly + crisp teal polka dots!
                const uint16_t limeHi  = f3Rgb(178, 236, 108);
                const uint16_t limeMid = f3Rgb(148, 214, 88);
                const uint16_t creamB  = f3Rgb(255, 236, 196);
                const uint16_t tealDot = f3Rgb(20, 168, 182);
                col = lerp565Fast(limeHi, limeMid, static_cast<unsigned>(clampf(vf * 18.0f, 0.0f, 16.0f)));
                const float bellyD = (uf - 0.52f) * (uf - 0.52f) * 4.2f + (vf - 0.90f) * (vf - 0.90f) * 14.5f;
                if (bellyD < 1.0f) {
                    col = (bellyD > 0.76f) ? lerp565Fast(creamB, col, 7u) : creamB;
                } else {
                    static constexpr float dots[7][3] = {
                        {0.22f, 0.28f, 0.085f}, {0.48f, 0.20f, 0.088f}, {0.36f, 0.48f, 0.088f},
                        {0.18f, 0.56f, 0.082f}, {0.30f, 0.74f, 0.075f}, {0.66f, 0.62f, 0.076f},
                        {0.62f, 0.34f, 0.068f},
                    };
                    for (int k = 0; k < 7; ++k) {
                        const float du = uf - dots[k][0], dv = vf - dots[k][1];
                        const float r = dots[k][2];
                        const float d2 = du * du + dv * dv;
                        if (d2 < r * r) {
                            col = (d2 > r * r * 0.76f) ? lerp565Fast(tealDot, col, 6u) : tealDot;
                            break;
                        }
                    }
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 7) {
                // #7 Neon Tetra: sleek steel-blue crown + BOLD wide glowing electric-cyan ribbon + smooth sweeping crimson tail wedge!
                const uint16_t silTop  = f3Rgb(88, 126, 178);
                const uint16_t silMid  = f3Rgb(166, 200, 228);
                const uint16_t neonCyn = f3Rgb(0, 228, 255);
                const uint16_t neonHot = f3Rgb(132, 255, 255);
                const uint16_t neonRed = f3Rgb(252, 40, 56);
                const uint16_t bellyWh = f3Rgb(242, 248, 252);
                if (vf < 0.22f) {
                    col = lerp565Fast(silTop, silMid, static_cast<unsigned>(vf * (12.0f / 0.22f)));
                } else if (vf < 0.54f) {
                    const float dC = fabsf(vf - 0.37f) * (1.0f / 0.16f);
                    col = (dC < 0.48f) ? neonHot : lerp565Fast(neonCyn, silMid, static_cast<unsigned>(clampf((dC - 0.48f) * 16.0f, 0.0f, 10.0f)));
                } else {
                    col = lerp565Fast(silMid, bellyWh, static_cast<unsigned>(clampf((vf - 0.54f) * 30.0f, 0.0f, 16.0f)));
                    // Smooth diagonal sweeping ruby-crimson wedge into lower tail root (ZERO abrupt box!)
                    const float wedgeEdge = 0.66f - (vf - 0.54f) * 0.62f;
                    if (uf < wedgeEdge && vf < 0.88f) {
                        const float rxT = clampf((wedgeEdge - uf) * 8.5f, 0.0f, 1.0f);
                        const float ryT = clampf((0.88f - vf) * 7.5f, 0.0f, 1.0f);
                        col = lerp565Fast(col, neonRed, static_cast<unsigned>(rxT * ryT * 16.0f));
                    }
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 8) {
                // #8 Angelfish: luminous warm cream-gold & champagne-pearl + 3 razor-crisp charcoal-indigo tiger bars (0 smudges!)
                const uint16_t goldTop  = f3Rgb(255, 232, 164);
                const uint16_t pearlMid = f3Rgb(252, 246, 226);
                const uint16_t aquaBot  = f3Rgb(218, 242, 238);
                const uint16_t barInk   = f3Rgb(46, 56, 92);
                const uint16_t barEdge  = f3Rgb(88, 104, 140);
                if (vf < 0.46f) {
                    col = lerp565Fast(goldTop, pearlMid, static_cast<unsigned>((vf / 0.46f) * 14.0f));
                } else {
                    col = lerp565Fast(pearlMid, aquaBot, static_cast<unsigned>(((vf - 0.46f) / 0.54f) * 10.0f));
                }
                if (uf > 0.58f && vf < 0.62f) {
                    col = lerp565Fast(col, f3Rgb(255, 224, 134), static_cast<unsigned>(clampf((uf - 0.58f) * 20.0f, 0.0f, 8.0f)));
                }
                const float vC = vf - 0.50f;
                // 3 iconic gently-curved vertical tiger stripes: eye bar (u~0.75), bold center bar (u~0.47), rear bar (u~0.19)
                const float dEye  = fabsf(uf - (0.75f - 0.06f * vC * vC));
                const float dMid  = fabsf(uf - (0.47f + 0.04f * vC * vC));
                const float dRear = fabsf(uf - (0.19f + 0.06f * vC * vC));
                const float midW  = 0.068f * (1.0f - 0.25f * vC * vC);
                const float eyeW  = 0.036f;
                const float rearW = 0.052f * (1.0f - 0.30f * vC * vC);
                const auto applyBar = [&](float d, float hw, bool softEye) {
                    if (d < hw) {
                        const float tB = d / hw;
                        const uint16_t bc = softEye ? lerp565Fast(barInk, barEdge, 5u) : barInk;
                        col = (tB > 0.72f) ? lerp565Fast(bc, col, static_cast<unsigned>((tB - 0.72f) * 42.0f)) : bc;
                    }
                };
                applyBar(dEye,  eyeW,  true);
                applyBar(dMid,  midW,  false);
                applyBar(dRear, rearW, false);
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 9) {
                // #9 Discus: plump luminous seafoam-turquoise pancake + ~5 BOLD sweeping coral-salmon waves + iridescent pearl-gold sheen!
                const uint16_t mintHi   = f3Rgb(138, 246, 222);
                const uint16_t mintLo   = f3Rgb(70, 212, 198);
                const uint16_t coralW   = f3Rgb(254, 112, 96);
                const uint16_t coralHi  = f3Rgb(255, 162, 136);
                const uint16_t turqW    = f3Rgb(24, 186, 218);
                const uint16_t iridGold = f3Rgb(252, 246, 178);
                const uint16_t iridAqua = f3Rgb(166, 254, 248);
                col = lerp565Fast(mintHi, mintLo, static_cast<unsigned>(clampf(vf * 16.0f, 0.0f, 16.0f)));
                if (uf > 0.04f && uf < 0.80f) {
                    const float waveU = uf + 0.068f * fastSin(vf * 9.8f + uf * 2.5f);
                    const float ph = waveU * 4.4f;
                    const float frac = ph - floorf(ph);
                    const float faceFade = clampf((0.80f - uf) * 8.5f, 0.0f, 1.0f);
                    if (frac < 0.38f) {
                        const float cEdge = fabsf(frac - 0.19f) / 0.19f;
                        const uint16_t cc = (cEdge < 0.38f) ? lerp565Fast(coralHi, iridGold, 5u) : (cEdge < 0.65f ? coralHi : coralW);
                        const float aa = (cEdge > 0.78f) ? clampf((1.0f - cEdge) * 4.5f, 0.0f, 1.0f) : 1.0f;
                        col = lerp565Fast(col, cc, static_cast<unsigned>(16.0f * faceFade * aa));
                    } else if (frac > 0.54f && frac < 0.80f) {
                        const float tCenter = 1.0f - fabsf(frac - 0.67f) * (1.0f / 0.13f);
                        const uint16_t tc = (tCenter > 0.52f) ? lerp565Fast(turqW, iridAqua, 8u) : turqW;
                        col = lerp565Fast(col, tc, static_cast<unsigned>(13.0f * faceFade));
                    }
                }
                if (vf < 0.16f || vf > 0.84f) {
                    const float rimT = (vf < 0.16f) ? ((0.16f - vf) * 6.25f) : ((vf - 0.84f) * 6.25f);
                    col = lerp565Fast(col, (vf < 0.16f) ? iridAqua : iridGold, static_cast<unsigned>(clampf(rimT * 7.5f, 0.0f, 7.0f)));
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 11) {
                // #11 Lionfish: crisp warm cream & vermilion candy-cane zebra bands tapering cleanly into coral-cream snout!
                const uint16_t creamC = f3Rgb(255, 242, 210);
                const uint16_t vermC  = f3Rgb(236, 76, 52);
                const uint16_t snoutC = f3Rgb(250, 182, 142);
                const float bend = (vf - 0.50f) * (vf - 0.50f) * 0.16f;
                const float ph = (uf - bend) * 6.2f;
                const float frac = ph - floorf(ph);
                if (frac < 0.48f) {
                    col = (frac > 0.43f || frac < 0.04f) ? lerp565Fast(vermC, creamC, 6u) : vermC;
                } else {
                    col = creamC;
                }
                if (uf > 0.80f) {
                    const float st = clampf((uf - 0.80f) * 5.0f, 0.0f, 1.0f);
                    col = lerp565Fast(col, snoutC, static_cast<unsigned>(st * 12.0f));
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 12) {
                // #12 Golden Puffer: vibrant sunshine-gold ball + cream belly + crisp vibrant turquoise polka dots!
                const uint16_t sunHi  = f3Rgb(255, 244, 88);
                const uint16_t sunMid = f3Rgb(254, 214, 42);
                const uint16_t creamB = f3Rgb(255, 238, 198);
                const uint16_t turqD  = f3Rgb(14, 186, 204);
                col = lerp565Fast(sunHi, sunMid, static_cast<unsigned>(clampf(vf * 16.0f, 0.0f, 16.0f)));
                const float bellyD = (uf - 0.52f) * (uf - 0.52f) * 4.2f + (vf - 0.90f) * (vf - 0.90f) * 14.5f;
                if (bellyD < 1.0f) {
                    col = (bellyD > 0.76f) ? lerp565Fast(creamB, col, 7u) : creamB;
                } else {
                    static constexpr float dots[7][3] = {
                        {0.26f, 0.24f, 0.095f}, {0.52f, 0.18f, 0.072f}, {0.68f, 0.24f, 0.058f},
                        {0.16f, 0.42f, 0.068f}, {0.36f, 0.44f, 0.066f}, {0.20f, 0.62f, 0.092f},
                        {0.62f, 0.66f, 0.074f},
                    };
                    for (int k = 0; k < 7; ++k) {
                        const float du = uf - dots[k][0], dv = vf - dots[k][1];
                        const float r = dots[k][2];
                        const float d2 = du * du + dv * dv;
                        if (d2 < r * r) {
                            col = (d2 > r * r * 0.76f) ? lerp565Fast(turqD, col, 6u) : turqD;
                            break;
                        }
                    }
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 13) {
                // #13 Coral Puffer: lush coral-salmon + curving cream zebra swirls + cream U-scale belly!
                const uint16_t coralHi  = f3Rgb(254, 154, 158);
                const uint16_t coralMid = f3Rgb(244, 118, 128);
                const uint16_t creamSw  = f3Rgb(255, 242, 216);
                const uint16_t uScaleC  = f3Rgb(236, 116, 126);
                col = lerp565Fast(coralHi, coralMid, static_cast<unsigned>(clampf(vf * 16.0f, 0.0f, 16.0f)));
                const float bellyD = (uf - 0.50f) * (uf - 0.50f) * 3.8f + (vf - 0.90f) * (vf - 0.90f) * 12.0f;
                if (bellyD < 1.0f) {
                    col = (bellyD > 0.80f) ? lerp565Fast(creamSw, col, 6u) : creamSw;
                    const float gy = vf * 10.0f;
                    const int rowI = int(gy);
                    const float gx = uf * 9.0f + ((rowI & 1) ? 0.5f : 0.0f);
                    const float du = (gx - floorf(gx)) - 0.5f;
                    const float dv = (gy - float(rowI)) - 0.5f;
                    const float r2 = du * du + dv * dv;
                    if (dv > 0.0f && r2 > 0.04f && r2 < 0.13f && bellyD < 0.76f) {
                        col = uScaleC;
                    }
                } else {
                    const float curve = vf + 0.28f * uf - 0.14f * fastSin(uf * 3.14159f);
                    const float swirlPh = curve * 4.4f;
                    const float sf = swirlPh - floorf(swirlPh);
                    const bool inFace = (uf > 0.64f && vf > 0.24f && vf < 0.64f);
                    if (!inFace && sf < 0.24f) {
                        col = (sf > 0.19f || sf < 0.03f) ? lerp565Fast(creamSw, col, 7u) : creamSw;
                    }
                }
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 18) {
                // #18 Yellow Boxfish: sunny marigold butter-cube (used for peduncle color matching; body uses 3D cube SDF!)
                const uint16_t topBut = f3Rgb(255, 242, 128);
                const uint16_t midYel = f3Rgb(254, 214, 54);
                col = (vf < 0.25f) ? lerp565Fast(topBut, midYel, static_cast<unsigned>(vf * 64.0f)) : midYel;
                col = crayonGrain(col, tx, ty, 1);
            } else if (id == 19) {
                // #19 Tancho Kohaku Koi: crisp snow-pearl porcelain + glossy lacquer vermilion-crimson Kohaku saddles!
                const uint16_t ivTop  = f3Rgb(255, 252, 244);
                const uint16_t ivBot  = f3Rgb(244, 230, 210);
                const uint16_t kohRed = f3Rgb(238, 62, 42);
                const uint16_t kohHi  = f3Rgb(252, 108, 68);
                col = lerp565Fast(ivTop, ivBot, static_cast<unsigned>(clampf((vf - 0.34f) * 24.0f, 0.0f, 16.0f)));
                // Sculpted lacquer Kohaku saddles (two flowing organic mid-back clouds + rear shoulder patch)
                const float m1 = (uf - 0.54f) * (uf - 0.54f) * 30.0f + (vf - 0.22f) * (vf - 0.22f) * 20.0f;
                const float m2 = (uf - 0.44f) * (uf - 0.44f) * 40.0f + (vf - 0.37f) * (vf - 0.37f) * 26.0f;
                const float r1 = (uf - 0.19f) * (uf - 0.19f) * 38.0f + (vf - 0.40f) * (vf - 0.40f) * 22.0f;
                const float dMin = std::min(m1, std::min(m2, r1));
                if (dMin < 1.0f && uf < 0.69f) {
                    const uint16_t rc = (dMin < 0.46f) ? kohHi : kohRed;
                    col = (dMin > 0.84f) ? lerp565Fast(rc, col, 6u) : rc;
                }
                // Signature Tancho crimson sun crown baked onto forehead top so it shines in side profile too!
                const float crownD = (uf - 0.79f) * (uf - 0.79f) * 86.0f + (vf - 0.19f) * (vf - 0.19f) * 62.0f;
                if (crownD < 1.0f) {
                    const uint16_t rc = (crownD < 0.42f) ? kohHi : kohRed;
                    col = (crownD > 0.78f) ? lerp565Fast(rc, col, 6u) : rc;
                }
                col = crayonGrain(col, tx, ty, 1);
            }
            dstSkin[ty * SkinW + tx] = col;
        }
    }

    // ===============================================================================================
    // 2. Pure Procedural HD 64x64 UV Tail Textures (bilinear AA + dilateFinBorderColors -> 0 halos!)
    // ===============================================================================================
    uint32_t *dstTail = cache->tail[slot];
    if (id == 20) {
        cache->tailTopPx[slot] = 9.2f;
        cache->tailBotPx[slot] = 9.2f;
    } else {
        const float tSpan = (id == 2) ? 17.8f
                          : (id == 5) ? 14.2f
                          : (id == 19) ? 12.8f
                          : (id == 0) ? 13.4f
                          : (id == 8) ? 9.4f
                          : (id == 1) ? 7.8f
                          : (id == 13) ? 7.4f
                          : (id == 11 || id == 12) ? 7.2f
                          : (id == 3 || id == 4 || id == 7) ? 6.8f
                          : (id == 6 || id == 18) ? 6.6f
                          : 5.8f; // #9 Discus compact fan
        cache->tailTopPx[slot] = tSpan;
        cache->tailBotPx[slot] = tSpan;
        for (int ty = 0; ty < TailH; ++ty) {
            const float vf = (float(ty) + 0.5f) / float(TailH);
            const float v = vf * 2.0f - 1.0f; // -1..+1
            const float av = fabsf(v);
            for (int tx = 0; tx < TailW; ++tx) {
                const float uf = (float(tx) + 0.5f) / float(TailW); // 0=root .. 1=tip
                const float pleat = fastCos(v * ((id == 2 || id == 5) ? 18.0f : 14.0f)) * (0.20f + 0.30f * uf);
                uint32_t out = 0u;
                if (id == 0) {
                    // #0 Goldfish: seamless plush billowing multi-scallop tangerine chiffon butterfly veil + bold curved cream rays!
                    const float outerH = 0.24f + 0.74f * fastSin(clampf(uf * 1.85f, 0.0f, 2.22f)) + 0.035f * fastSin(uf * 10.0f);
                    const float cT = clampf((uf - 0.40f) * (1.0f / 0.60f), 0.0f, 1.0f);
                    const float cleft = 0.36f * cT * (0.45f + 0.55f * cT); // Smooth organic curved waist bay (zero detached ovals!)
                    const float lobeD = av - 0.52f;
                    const float uMax = 0.89f - 0.34f * lobeD * lobeD + 0.072f * fastSin(v * 11.5f);
                    if (av <= outerH && av >= cleft && uf <= uMax) {
                        const bool edge = (uf > 0.08f) && (outerH - av < 0.085f || (cleft > 0.03f && av - cleft < 0.085f) || uMax - uf < 0.085f);
                        uint16_t c;
                        if (uf < 0.46f) c = lerp565Fast(f3Rgb(252, 92, 18), f3Rgb(255, 128, 36), static_cast<unsigned>((uf / 0.46f) * 16.0f));
                        else c = lerp565Fast(f3Rgb(255, 128, 36), f3Rgb(255, 178, 102), static_cast<unsigned>(((uf - 0.46f) / 0.54f) * 15.0f));
                        // 3 bold S-curved butter-gold silk ribbon veins per lobe matching goldfish.png!
                        const float veinAng = atan2f(v * 0.90f, uf + 0.08f) + 0.14f * fastSin(uf * 5.2f);
                        const float ray = fabsf(fastSin(veinAng * 9.5f));
                        if (!edge && ray < 0.25f && uf > 0.12f && uf < uMax - 0.06f) {
                            c = lerp565Fast(c, f3Rgb(255, 238, 134), (ray < 0.14f) ? 13u : 8u);
                        }
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), edge ? 13u : 15u, edge, pleat);
                    }
                } else if (id == 1) {
                    // #1 Blue Tang: wide-rooted sunny yellow forked wedge tail with crisp dark rim & sunlit rays (0 peduncle pinch!)
                    const float halfH = 0.34f + 0.64f * uf;
                    const float uMax = 0.86f + 0.13f * av * av;
                    if (av <= halfH && uf <= uMax) {
                        const bool edge = (uf > 0.08f) && (halfH - av < 0.10f || uMax - uf < 0.09f);
                        const bool ray = (fabsf(v) < 0.055f || fabsf(av - 0.38f * uf) < 0.045f) && uf > 0.16f && uf < 0.78f;
                        uint16_t c = ray ? f3Rgb(255, 252, 206) : lerp565Fast(f3Rgb(255, 224, 38), f3Rgb(255, 242, 112), static_cast<unsigned>(uf * 10.0f));
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                    }
                } else if (id == 2) {
                    // #2 Betta: GRAND slender-waist deeply-ruffled baroque halfmoon veil + vivid magenta->turquoise + crisp white veins!
                    const float ang = atan2f(v * 0.92f, uf + 0.06f);
                    const float rad = sqrtf(uf * uf * 0.88f + v * v * 0.84f);
                    const float rLim = 0.88f + 0.085f * fastSin(ang * 8.5f) + 0.035f * fastCos(ang * 16.0f);
                    const float halfH = 0.18f + 0.84f * powf(std::min(1.0f, uf + 0.02f), 0.70f);
                    if (rad <= rLim && av <= halfH) {
                        const bool edge = (uf > 0.08f) && (rLim - rad < 0.042f || halfH - av < 0.042f);
                        uint16_t c;
                        if (rad < 0.34f) c = lerp565Fast(f3Rgb(186, 108, 236), f3Rgb(244, 62, 166), static_cast<unsigned>((rad / 0.34f) * 16.0f));
                        else if (rad < 0.66f) c = lerp565Fast(f3Rgb(244, 62, 166), f3Rgb(118, 198, 234), static_cast<unsigned>(((rad - 0.34f) / 0.32f) * 16.0f));
                        else c = lerp565Fast(f3Rgb(118, 198, 234), f3Rgb(62, 224, 218), static_cast<unsigned>(((rad - 0.66f) / 0.34f) * 15.0f));
                        // Crisp bright pearl-white curved silk veins matching betta.png!
                        const float veinAng = ang + 0.14f * fastSin(rad * 4.5f);
                        const float rayS = fabsf(fastSin(veinAng * 12.0f));
                        if (!edge && rayS < 0.17f && rad > 0.12f && rad < rLim - 0.05f) {
                            c = lerp565Fast(c, f3Rgb(255, 248, 255), (rayS < 0.09f) ? 13u : 8u);
                        }
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), edge ? 10u : 15u, edge, pleat);
                    }
                } else if (id == 3) {
                    // #3 Clownfish: plump rounded vermilion-orange fan tail with crisp bold black-inked outer margin & cream rays!
                    const float halfH = 0.34f + 0.60f * fastSin(uf * 2.15f);
                    const float uMax = 0.94f - 0.16f * av * av;
                    if (av <= halfH && uf <= uMax) {
                        const bool edge = (uf > 0.10f) && (halfH - av < 0.12f || uMax - uf < 0.11f);
                        uint16_t c = lerp565Fast(f3Rgb(252, 108, 38), f3Rgb(255, 168, 86), static_cast<unsigned>(uf * 14.0f));
                        const float ray = fabsf(fastSin(v * 11.0f));
                        if (!edge && ray < 0.18f && uf > 0.18f && uf < 0.78f) c = lerp565Fast(c, f3Rgb(255, 238, 198), 8u);
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                    }
                } else if (id == 4) {
                    // #4 Pearl Gourami: graceful soft rounded rose-lilac fan tail dotted with fine shimmering pearls!
                    const float halfH = 0.34f + 0.60f * fastSin(uf * 2.10f);
                    const float uMax = 0.94f - 0.15f * av * av;
                    if (av <= halfH && uf <= uMax) {
                        const bool edge = (uf > 0.10f) && (halfH - av < 0.095f || uMax - uf < 0.085f);
                        uint16_t c = lerp565Fast(f3Rgb(240, 152, 186), f3Rgb(224, 178, 214), static_cast<unsigned>(uf * 14.0f));
                        const float gx = uf * 7.2f, gy = vf * 7.6f;
                        const float du = (gx - floorf(gx)) - 0.5f, dv = (gy - float(int(gy))) - 0.5f;
                        if (!edge && du * du + dv * dv < 0.080f) c = lerp565Fast(c, f3Rgb(255, 252, 248), 12u);
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), 14u, edge, pleat);
                    }
                } else if (id == 5) {
                    // #5 Fancy Guppy: plush rounded scalloped shell-fan (slender turquoise waist -> warm apricot silk -> coral rim + vivid orange flames + bold blue jewels!)
                    const float ang = atan2f(v * 0.94f, uf + 0.04f);
                    const float halfH = 0.14f + 0.86f * fastSin(clampf(uf * 1.95f, 0.0f, 2.28f));
                    const float rad = sqrtf((uf - 0.04f) * (uf - 0.04f) * 0.96f + v * v * 0.84f);
                    const float rLim = 0.87f + 0.065f * fabsf(fastSin(ang * 4.5f));
                    if (av <= halfH && rad <= rLim) {
                        const bool edge = (uf > 0.08f) && (rLim - rad < 0.068f || halfH - av < 0.068f);
                        // Warm golden-apricot silk base + juicy coral-orange scalloped cloud rim!
                        uint16_t c = f3Rgb(255, 212, 114);
                        if (rLim - rad < 0.15f || halfH - av < 0.12f) {
                            const float rimT = clampf(std::max((0.15f - (rLim - rad)) * 6.5f, (0.12f - (halfH - av)) * 8.0f), 0.0f, 1.0f);
                            c = lerp565Fast(c, f3Rgb(252, 116, 82), static_cast<unsigned>(rimT * 15.0f));
                        }
                        // 5 bold radiating fiery tangerine-gold flame teardrops fanning cleanly from waist (guppy.png!)
                        if (!edge && uf > 0.14f && rad < rLim - 0.11f) {
                            static constexpr float fRays[5] = {0.0f, -0.38f, 0.38f, -0.74f, 0.74f};
                            const float uFlame = clampf((rad - 0.14f) * (1.0f / 0.64f), 0.0f, 1.0f);
                            const float flameW = 0.165f * fastSin(powf(uFlame, 0.72f) * 3.14159f);
                            for (int k = 0; k < 5; ++k) {
                                const float da = fabsf(ang - fRays[k]);
                                if (da < flameW) {
                                    const bool isCore = (da < flameW * 0.46f && rad < 0.56f);
                                    const bool isRose = (k >= 3);
                                    c = isCore ? f3Rgb(255, 214, 48) : (isRose ? f3Rgb(248, 94, 82) : f3Rgb(255, 102, 22));
                                    break;
                                }
                            }
                            // 11 bold punchy cornflower-cobalt radial oval jewels between flames & outer scallops!
                            static constexpr float gJewels[11][4] = {
                                {0.34f, -0.20f, 0.12f, 0.095f}, {0.34f,  0.20f, 0.12f, 0.095f},
                                {0.42f, -0.56f, 0.11f, 0.095f}, {0.42f,  0.56f, 0.11f, 0.095f},
                                {0.64f, -0.21f, 0.10f, 0.085f}, {0.64f,  0.21f, 0.10f, 0.085f},
                                {0.68f, -0.58f, 0.13f, 0.105f}, {0.68f,  0.58f, 0.13f, 0.105f},
                                {0.76f, -0.37f, 0.10f, 0.085f}, {0.76f,  0.37f, 0.10f, 0.085f},
                                {0.78f,  0.00f, 0.09f, 0.075f},
                            };
                            for (int k = 0; k < 11; ++k) {
                                const float du = (rad - gJewels[k][0]) / gJewels[k][2];
                                const float da = (ang - gJewels[k][1]) / gJewels[k][3];
                                const float d2 = du * du + da * da;
                                if (d2 < 1.0f) {
                                    const uint16_t jCol = f3Rgb(42, 124, 236);
                                    c = (d2 > 0.72f) ? lerp565Fast(jCol, c, 5u) : jCol;
                                    break;
                                }
                            }
                        }
                        // Seamless turquoise-mint waist transition bridging smoothly out of peduncle!
                        if (uf < 0.20f) {
                            const float tq = clampf((0.20f - uf) * (1.0f / 0.20f), 0.0f, 1.0f);
                            c = lerp565Fast(c, f3Rgb(96, 226, 224), static_cast<unsigned>(tq * tq * 15.0f));
                        }
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), edge ? 14u : 15u, edge, pleat);
                    }
                } else if (id == 7) {
                    // #7 Neon Tetra: crystalline deeply-forked V-tail with smooth sweeping crimson base wedge!
                    const float outerH = 0.22f + 0.76f * uf;
                    const float innerV = std::max(0.0f, (uf - 0.34f) * 1.18f);
                    const float uMax = 0.96f - 0.08f * (1.0f - av);
                    if (av <= outerH && av >= innerV && uf <= uMax) {
                        const bool edge = (uf > 0.10f) && (outerH - av < 0.09f || (innerV > 0.02f && av - innerV < 0.09f) || uMax - uf < 0.08f);
                        uint16_t c = lerp565Fast(f3Rgb(206, 238, 254), f3Rgb(248, 254, 255), static_cast<unsigned>(uf * 12.0f));
                        if (uf < 0.42f && v > -0.18f) {
                            const float rt = clampf((0.42f - uf) * 2.8f, 0.0f, 1.0f) * clampf((v + 0.18f) * 2.4f, 0.0f, 1.0f);
                            c = lerp565Fast(c, f3Rgb(252, 54, 68), static_cast<unsigned>(rt * 15.0f));
                        }
                        const float rayD = fabsf(fastSin((av - 0.42f * uf) * 18.0f));
                        if (!edge && rayD < 0.18f && uf > 0.22f) c = f3Rgb(255, 255, 255);
                        out = packFinTexel(c, edge ? 11u : 13u, edge, pleat);
                    }
                } else if (id == 8) {
                    // #8 Angelfish: sleek curved sweeping LYRE-TAIL with elongated pointed upper & lower filament tips!
                    const float outerH = 0.30f + 0.68f * sqrtf(std::min(1.0f, uf + 0.04f));
                    const float uMax = 0.60f + 0.39f * av * av;
                    if (av <= outerH && uf <= uMax) {
                        const bool edge = (uf > 0.08f) && (outerH - av < 0.085f || uMax - uf < 0.080f);
                        uint16_t c = lerp565Fast(f3Rgb(252, 234, 174), f3Rgb(166, 234, 234), static_cast<unsigned>(uf * 14.0f));
                        const float ray = fabsf(fastSin(v * 14.0f));
                        if (!edge && ray < 0.16f && uf > 0.12f) c = lerp565Fast(c, f3Rgb(255, 254, 248), 9u);
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), edge ? 13u : 14u, edge, pleat);
                    }
                } else if (id == 9) {
                    // #9 Discus: neat compact rounded mint-aqua fan tail with crisp turquoise rays!
                    const float halfH = 0.34f + 0.56f * fastSin(uf * 2.2f);
                    const float uMax = 0.92f - 0.16f * av * av;
                    if (av <= halfH && uf <= uMax) {
                        const bool edge = (uf > 0.10f) && (halfH - av < 0.11f || uMax - uf < 0.095f);
                        const float ray = fabsf(fastSin(v * 9.5f));
                        uint16_t c = (ray < 0.24f) ? f3Rgb(22, 184, 208) : f3Rgb(136, 242, 216);
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                    }
                } else if (id == 11) {
                    // #11 Lionfish: crisp scalloped candy-cane red-and-cream radiating fan tail!
                    const float halfH = 0.28f + 0.68f * fastSin(uf * 2.1f);
                    const float uMax = 0.90f + 0.055f * fastSin(v * 14.0f) - 0.12f * av * av;
                    if (av <= halfH && uf <= uMax) {
                        const bool edge = (uf > 0.10f) && (halfH - av < 0.095f || uMax - uf < 0.085f);
                        const float ray = fabsf(fastSin(v * 11.0f));
                        uint16_t c = (uf > uMax - 0.16f || ray < 0.26f) ? f3Rgb(255, 242, 210) : f3Rgb(236, 80, 56);
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                    }
                } else if (id == 19) {
                    // #19 Tancho Koi: sweeping billowing double-lobe pearl-ivory silk veil tail with warm vermilion-peach streaks!
                    const float outerH = 0.24f + 0.74f * sqrtf(std::min(1.0f, uf + 0.05f));
                    const float innerV = std::max(0.0f, (uf - 0.44f) * 0.72f);
                    const float uMax = 0.95f - 0.12f * (1.0f - av) * (1.0f - av);
                    if (av <= outerH && av >= innerV && uf <= uMax) {
                        const bool edge = (uf > 0.09f) && (outerH - av < 0.082f || (innerV > 0.02f && av - innerV < 0.082f) || uMax - uf < 0.082f);
                        uint16_t c = lerp565Fast(f3Rgb(255, 248, 236), f3Rgb(255, 218, 192), static_cast<unsigned>(uf * 12.0f));
                        // Graceful vermilion-coral inner streak near tail root matching koi.png
                        if (uf < 0.44f && av > 0.16f && av < 0.56f) {
                            const float rt = clampf((0.44f - uf) * 3.0f, 0.0f, 1.0f);
                            c = lerp565Fast(c, f3Rgb(246, 114, 78), static_cast<unsigned>(rt * 9.0f));
                        }
                        const float ray = fabsf(fastSin((av - 0.30f * uf) * 20.0f));
                        if (!edge && ray < 0.16f && uf > 0.14f) c = lerp565Fast(c, f3Rgb(255, 254, 250), 10u);
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), edge ? 13u : 15u, edge, pleat);
                    }
                } else {
                    // Puffers (#6 bubble-pink, #12 golden-orange, #13 lush mint-teal) & #18 Boxfish (orange-gold) plump heart-petal tail!
                    const float lobeC = (v >= 0.0f) ? 0.44f : -0.44f;
                    const float dLobe = ((uf - 0.52f) * (uf - 0.52f)) * 4.0f + ((v - lobeC) * (v - lobeC)) * 4.2f;
                    const bool stem = (uf < 0.44f && av < 0.38f + 0.50f * uf);
                    if (dLobe <= 1.0f || stem) {
                        const float minEdgeU = 0.22f;
                        const bool edge = (uf > minEdgeU) && ((dLobe > 0.76f && !stem) || (stem && av > 0.32f + 0.50f * uf));
                        uint16_t cA = (id == 6) ? f3Rgb(254, 148, 192)
                                    : (id == 13) ? f3Rgb(48, 198, 180)
                                    : f3Rgb(252, 162, 56);
                        uint16_t cB = (id == 6) ? f3Rgb(255, 212, 232)
                                    : (id == 13) ? f3Rgb(146, 242, 228)
                                    : f3Rgb(255, 216, 118);
                        uint16_t c = lerp565Fast(cA, cB, static_cast<unsigned>(uf * 12.0f));
                        if (!edge && fabsf(av - 0.44f) < 0.075f && uf > 0.22f && uf < 0.80f) c = f3Rgb(255, 252, 246);
                        out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                    }
                }
                dstTail[ty * TailW + tx] = out;
            }
        }
    }

    // ===============================================================================================
    // 3. Pure Procedural HD 64x32 UV Dorsal & Anal Fin Textures (all 15 fish species!)
    // ===============================================================================================
    uint32_t *dstDors = cache->dorsal[slot];
    uint32_t *dstAnal = cache->anal[slot];
    cache->hasDorsal[slot] = false;
    cache->hasAnal[slot] = false;
    cache->dorsHPx[slot] = 0.0f;
    cache->analHPx[slot] = 0.0f;

    if (id != 20) {
        const auto bakeFin = [&](bool isDorsal, uint32_t *dst, float &outH, bool &outHas) {
            if (!isDorsal && (id == 1 || id == 5)) { outHas = false; return; } // Blue Tang & Guppy: iconic dorsal sail only!
            outHas = true;
            outH = (id == 8) ? 16.0f
                 : (id == 2) ? (isDorsal ? 13.8f : 13.8f)
                 : (id == 11) ? (isDorsal ? 13.2f : 11.4f)
                 : (id == 0) ? (isDorsal ? 9.2f : 5.4f)
                 : (id == 19) ? (isDorsal ? 7.4f : 4.6f)
                 : (id == 5) ? 6.8f
                 : (id == 3) ? (isDorsal ? 5.8f : 4.4f)
                 : (id == 6 || id == 13) ? (isDorsal ? 5.4f : 4.0f)
                 : (id == 12) ? (isDorsal ? 5.2f : 3.8f)
                 : (id == 18) ? (isDorsal ? 5.0f : 3.8f)
                 : (id == 4) ? (isDorsal ? 5.4f : 5.6f)
                 : (id == 7) ? (isDorsal ? 5.0f : 3.4f)
                 : (id == 1) ? 4.6f
                 : 3.0f; // #9 Discus uniform circular hugging crescent rim!
            for (int ty = 0; ty < FinH; ++ty) {
                const float vf = (float(ty) + 0.5f) / float(FinH); // 0=body base .. 1=tip
                for (int tx = 0; tx < FinW; ++tx) {
                    const float uf = (float(tx) + 0.5f) / float(FinW); // 0=rear .. 1=front
                    const float pleat = fastCos(uf * 18.0f) * (0.20f + 0.28f * vf);
                    uint32_t out = 0u;
                    if (id == 0) {
                        // #0 Goldfish: tall chunky 3-scallop tangerine-to-peach dorsal crown + bold curved cream rays (goldfish.png!)
                        const float u0 = isDorsal ? 0.14f : 0.24f;
                        const float u1 = isDorsal ? 0.80f : 0.62f;
                        if (uf >= u0 && uf <= u1) {
                            const float t = (uf - u0) / (u1 - u0);
                            const float env = fastSin(powf(t, isDorsal ? 0.68f : 0.78f) * 3.14159f);
                            const float h = (isDorsal ? 0.84f : 0.80f) * env + (isDorsal ? 0.10f * fabsf(fastSin(t * 9.42f)) * env : 0.0f);
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.13f && vf > 0.12f);
                                uint16_t c = lerp565Fast(f3Rgb(252, 102, 24), f3Rgb(255, 198, 128), static_cast<unsigned>(vf * 14.0f));
                                const float ray = fabsf(fastSin((uf - vf * 0.28f) * 24.0f));
                                if (!edge && ray < 0.24f && vf > 0.14f) c = lerp565Fast(c, f3Rgb(255, 242, 158), 12u);
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        }
                    } else if (id == 1) {
                        // #1 Blue Tang vibrant sunny-yellow dorsal arch!
                        if (uf >= 0.08f && uf <= 0.88f) {
                            const float t = (uf - 0.08f) * (1.0f / 0.80f);
                            const float h = 0.88f * fastSin(t * 3.14159f);
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.20f && vf > 0.14f);
                                const uint16_t c = lerp565Fast(f3Rgb(255, 218, 34), f3Rgb(255, 244, 116), static_cast<unsigned>(vf * 12.0f));
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        }
                    } else if (id == 2) {
                        // #2 Betta: LUSH wide sweeping baroque dorsal sail & trailing anal silk skirt (clearly separated from tail, betta.png!)
                        const float uLead = isDorsal
                            ? (0.90f - 0.26f * vf * vf + 0.04f * fastSin(vf * 9.0f))
                            : (0.88f - 0.24f * vf * vf + 0.04f * fastSin(vf * 9.0f));
                        const float uTrail = isDorsal
                            ? (0.22f - 0.20f * vf + 0.05f * fastSin(vf * 5.0f))
                            : (0.16f - 0.14f * vf + 0.05f * fastSin(vf * 5.0f));
                        const float hMax = 0.88f + 0.07f * fastSin(uf * 24.0f);
                        // Add dainty pointed ventral pelvic fin tip beneath throat for anal curtain!
                        const bool inPelvic = (!isDorsal && uf >= 0.80f && uf <= 0.96f && vf <= (0.64f * fastSin(((uf - 0.80f) / 0.16f) * 3.14159f)));
                        const bool inCurtain = (uf >= uTrail && uf <= uLead && vf <= hMax);
                        if (inCurtain || inPelvic) {
                            const bool cEdge = inCurtain && (vf > 0.08f) && (uLead - uf < 0.038f || uf - uTrail < 0.038f || hMax - vf < 0.064f);
                            const bool pEdge = inPelvic && !inCurtain && (vf > 0.10f) && (vf > 0.64f * fastSin(((uf - 0.80f) / 0.16f) * 3.14159f) - 0.085f);
                            const bool edge = cEdge || pEdge;
                            uint16_t c;
                            if (vf < 0.36f) c = lerp565Fast(f3Rgb(244, 62, 166), f3Rgb(192, 108, 236), static_cast<unsigned>((vf / 0.36f) * 16.0f));
                            else if (vf < 0.68f) c = lerp565Fast(f3Rgb(192, 108, 236), f3Rgb(72, 224, 218), static_cast<unsigned>(((vf - 0.36f) / 0.32f) * 16.0f));
                            else c = f3Rgb(92, 238, 228);
                            const float ray = fabsf(fastSin((uf + vf * 0.36f) * 26.0f));
                            if (!edge && ray < 0.18f && vf > 0.10f && vf < hMax - 0.08f) {
                                c = lerp565Fast(c, f3Rgb(255, 248, 255), (ray < 0.10f) ? 13u : 8u);
                            }
                            out = packFinTexel(crayonGrain(c, tx, ty, 1), edge ? 10u : 15u, edge, pleat);
                        }
                    } else if (id == 3) {
                        // #3 Clownfish: ICONIC TWIN-LOBED rounded dorsal fin with crisp bold black-inked tips!
                        if (isDorsal) {
                            float h = 0.0f;
                            if (uf >= 0.14f && uf <= 0.46f) {
                                const float t1 = (uf - 0.14f) / 0.32f;
                                h = 0.76f * sqrtf(std::max(0.0f, fastSin(t1 * 3.14159f)));
                            } else if (uf >= 0.44f && uf <= 0.82f) {
                                const float t2 = (uf - 0.44f) / 0.38f;
                                h = std::max(h, 0.90f * sqrtf(std::max(0.0f, fastSin(t2 * 3.14159f))));
                            }
                            if (h > 0.05f && vf <= h) {
                                const bool edge = (vf > h - 0.18f && vf > 0.14f);
                                uint16_t c = lerp565Fast(f3Rgb(252, 106, 36), f3Rgb(255, 166, 82), static_cast<unsigned>(vf * 12.0f));
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        } else if (uf >= 0.20f && uf <= 0.56f) {
                            const float t = (uf - 0.20f) / 0.36f;
                            const float h = 0.82f * sqrtf(std::max(0.0f, fastSin(t * 3.14159f)));
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.18f && vf > 0.14f);
                                uint16_t c = lerp565Fast(f3Rgb(252, 114, 42), f3Rgb(255, 178, 98), static_cast<unsigned>(vf * 12.0f));
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        }
                    } else if (id == 4) {
                        // #4 Pearl Gourami: long low flat-crowned rounded blanket hugging sleek leaf body + delicate fine pearls!
                        const float u0 = isDorsal ? 0.04f : 0.04f;
                        const float u1 = isDorsal ? 0.86f : 0.90f;
                        if (uf >= u0 && uf <= u1) {
                            const float t = (uf - u0) / (u1 - u0);
                            const float sArch = std::max(0.0f, fastSin(t * 3.14159f));
                            const float h = 0.86f * powf(sArch, 0.38f); // Long smooth pillow blanket, NEVER pointy diamond!
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.15f && vf > 0.14f);
                                uint16_t c = lerp565Fast(f3Rgb(240, 150, 184), f3Rgb(220, 180, 218), static_cast<unsigned>(vf * 14.0f));
                                const float ray = fabsf(fastSin((uf - vf * 0.35f) * 26.0f));
                                if (!edge && ray < 0.15f) c = lerp565Fast(c, f3Rgb(255, 242, 248), 8u);
                                const float gx = uf * 11.0f, gy = vf * 4.4f;
                                const float du = (gx - floorf(gx)) - 0.5f, dv = (gy - float(int(gy))) - 0.5f;
                                if (!edge && du * du + dv * dv < 0.085f) c = lerp565Fast(c, f3Rgb(255, 253, 250), 12u);
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 14u, edge, pleat);
                            }
                        }
                    } else if (id == 5) {
                        // #5 Fancy Guppy: luminous butter-cream scalloped dorsal fan + coral rim + fiery orange rays & 3 sky-blue jewels (guppy.png!)
                        if (uf >= 0.06f && uf <= 0.68f) {
                            const float t = (uf - 0.06f) / 0.62f;
                            const float env = fastSin(powf(t, 0.64f) * 3.14159f);
                            const float h = 0.84f * env + 0.08f * fabsf(fastSin(t * 12.56f)) * env;
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.14f && vf > 0.12f);
                                uint16_t c = (vf > h - 0.28f) ? f3Rgb(250, 140, 108) : f3Rgb(255, 234, 168);
                                if (!edge && vf < h - 0.22f && fabsf(fastSin((uf - vf * 0.25f) * 26.0f)) < 0.30f) {
                                    c = f3Rgb(252, 122, 42);
                                }
                                if (!edge && vf > 0.24f) {
                                    static constexpr float dSpots[3][2] = {{0.22f, 0.46f}, {0.38f, 0.56f}, {0.54f, 0.44f}};
                                    for (int k = 0; k < 3; ++k) {
                                        const float du = (uf - dSpots[k][0]) * 1.45f;
                                        const float dv = (vf - dSpots[k][1]) * 0.72f;
                                        if (du * du + dv * dv < 0.012f) { c = f3Rgb(52, 134, 232); break; }
                                    }
                                }
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        }
                    } else if (id == 7) {
                        // #7 Neon Tetra crisp icy-translucent triangular-rounded dorsal & small anal fin!
                        const float u0 = isDorsal ? 0.26f : 0.16f;
                        const float u1 = isDorsal ? 0.68f : 0.46f;
                        if (uf >= u0 && uf <= u1) {
                            const float t = (uf - u0) / (u1 - u0);
                            const float h = 0.88f * fastSin(powf(t, 0.65f) * 3.14159f);
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.15f && vf > 0.14f);
                                uint16_t c = lerp565Fast(f3Rgb(202, 238, 254), f3Rgb(248, 254, 255), static_cast<unsigned>(vf * 12.0f));
                                if (!edge && fabsf(fastSin((uf - vf * 0.2f) * 30.0f)) < 0.20f) c = f3Rgb(255, 255, 255);
                                out = packFinTexel(c, edge ? 11u : 13u, edge, pleat);
                            }
                        }
                    } else if (id == 8) {
                        // #8 Angelfish: razor-clean soaring curved crescent sails (solid taper tip -> 0 detached dots!)
                        const float uLead = 0.90f - 0.68f * powf(vf, 0.84f);
                        const float uTrail = 0.16f + 0.08f * fastSin(vf * 3.14159f) - 0.14f * vf * vf;
                        if (uf >= uTrail && uf <= uLead && vf <= 0.90f) {
                            const bool edge = (vf > 0.10f) && (uLead - uf < 0.058f || uf - uTrail < 0.058f || vf > 0.84f);
                            const float relU = (uf - uTrail) / std::max(0.06f, uLead - uTrail);
                            uint16_t c;
                            if (relU > 0.64f && vf < 0.56f) {
                                c = lerp565Fast(f3Rgb(254, 226, 140), f3Rgb(166, 232, 230), static_cast<unsigned>(vf * 20.0f));
                            } else if (relU > 0.38f && relU < 0.56f && vf < 0.68f) {
                                c = lerp565Fast(f3Rgb(52, 66, 110), f3Rgb(118, 184, 210), static_cast<unsigned>(vf * 16.0f));
                            } else {
                                c = lerp565Fast(f3Rgb(132, 228, 230), f3Rgb(198, 246, 242), static_cast<unsigned>(vf * 12.0f));
                            }
                            const float ray = fabsf(fastSin((relU * 14.0f) + vf * 4.0f));
                            if (!edge && ray < 0.16f && vf > 0.12f) c = lerp565Fast(c, f3Rgb(255, 254, 248), 10u);
                            out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                        }
                    } else if (id == 9) {
                        // #9 Discus: UNIFORM-HEIGHT circular hugging crescent rim (keeps 1:1 round pancake silhouette!)
                        if (uf >= 0.08f && uf <= 0.86f) {
                            const float t = (uf - 0.08f) * (1.0f / 0.78f);
                            const float h = 0.84f * powf(std::max(0.0f, fastSin(t * 3.14159f)), 0.32f);
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.18f && vf > 0.14f);
                                const float stripe = fabsf(fastSin((uf - vf * 0.22f) * 24.0f));
                                uint16_t c = (stripe < 0.28f) ? f3Rgb(22, 184, 208) : f3Rgb(132, 242, 216);
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        }
                    } else if (id == 11) {
                        // #11 Lionfish: 4 plush wide candy-cane feathered fan lobes with airy translucent peach webbing
                        const int nSpines = 4;
                        const float uMin = isDorsal ? 0.05f : 0.10f;
                        const float uMax = isDorsal ? 0.93f : 0.88f;
                        if (uf >= uMin && uf <= uMax) {
                            const float t = (uf - uMin) / (uMax - uMin);
                            const float fanU = t + (t - 0.48f) * vf * 0.12f;
                            const float sf = fanU * float(nSpines);
                            const int sIdx = std::min(nSpines - 1, std::max(0, int(floorf(sf))));
                            const float local = fabsf((sf - float(sIdx)) - 0.5f) * 2.0f; // 0=feather center, 1=mid-gap
                            const float env = 0.76f + 0.22f * fastSin(clampf(t, 0.0f, 1.0f) * 3.14159f);
                            const float webH = env * (0.48f + 0.10f * (1.0f - local));
                            const float featherW = 0.66f - 0.12f * vf * vf;
                            const bool inBulb = (local < 0.64f) && (vf > env - 0.20f) && (vf <= env + 0.02f);
                            const bool inSpine = (local < featherW) && (vf <= env);
                            const bool inWeb = (vf <= webH);
                            if (inBulb || inSpine || inWeb) {
                                const uint16_t verm = f3Rgb(242, 84, 58);
                                const uint16_t crm  = f3Rgb(255, 244, 216);
                                const uint16_t web  = f3Rgb(252, 184, 158);
                                if (inBulb) {
                                    const bool bEdge = (local > 0.54f || vf > env - 0.045f);
                                    out = packFinTexel(crm, 15u, bEdge, pleat);
                                } else if (inSpine) {
                                    const bool sEdge = (vf > webH) && (local > featherW - 0.09f);
                                    const int band = int(vf * 3.1f + float(sIdx & 1) * 0.45f);
                                    out = packFinTexel((band & 1) ? crm : verm, 15u, sEdge, pleat);
                                } else {
                                    out = packFinTexel(web, 10u, false, pleat);
                                }
                            }
                        }
                    } else if (id == 19) {
                        // #19 Tancho Koi: graceful sweeping pearl-ivory dorsal sail (with vermilion front blush) & soft anal fin!
                        const float u0 = isDorsal ? 0.16f : 0.20f;
                        const float u1 = isDorsal ? 0.74f : 0.54f;
                        if (uf >= u0 && uf <= u1) {
                            const float t = (uf - u0) / (u1 - u0);
                            const float h = (isDorsal ? 0.90f : 0.80f) * fastSin(powf(t, 0.72f) * 3.14159f);
                            if (vf <= h) {
                                const bool edge = (vf > h - 0.13f && vf > 0.12f);
                                uint16_t c = lerp565Fast(f3Rgb(255, 248, 236), f3Rgb(255, 224, 202), static_cast<unsigned>(vf * 12.0f));
                                if (isDorsal && t > 0.58f && vf < 0.55f) c = lerp565Fast(c, f3Rgb(242, 86, 56), 8u);
                                if (!edge && fabsf(fastSin((uf - vf * 0.22f) * 24.0f)) < 0.16f) c = f3Rgb(255, 254, 250);
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        }
                    } else {
                        // Puffers (#6 plump bubble-pink petals, #12 golden-orange, #13 mint-teal) & #18 Boxfish (bubbly orange-gold)!
                        const float u0 = isDorsal ? 0.28f : 0.32f;
                        const float u1 = isDorsal ? 0.70f : 0.66f;
                        if (uf >= u0 && uf <= u1) {
                            const float t = (uf - u0) / (u1 - u0);
                            const float sA = std::max(0.0f, fastSin(t * 3.14159f));
                            const float scWave = isDorsal ? (0.06f * fabsf(fastSin(t * 3.14159f * 3.0f))) : 0.0f;
                            const float h = 0.88f * sqrtf(sA) + scWave; // Plump rounded bubbly petals matching Original Art!
                            if (vf <= h) {
                                const bool edge = (vf > h - (id == 18 ? 0.11f : 0.15f) && vf > 0.14f);
                                uint16_t cA = (id == 6) ? f3Rgb(254, 146, 192)
                                            : (id == 13) ? f3Rgb(48, 198, 180)
                                            : f3Rgb(252, 162, 56);
                                uint16_t cB = (id == 6) ? f3Rgb(255, 212, 232)
                                            : (id == 13) ? f3Rgb(146, 242, 228)
                                            : f3Rgb(255, 218, 120);
                                uint16_t c = lerp565Fast(cA, cB, static_cast<unsigned>(vf * 10.0f));
                                if (!edge && fabsf(fastSin(t * 9.4f)) < 0.16f && vf > 0.18f && vf < h - 0.18f) c = f3Rgb(255, 252, 246);
                                out = packFinTexel(crayonGrain(c, tx, ty, 1), 15u, edge, pleat);
                            }
                        }
                    }
                    dst[ty * FinW + tx] = out;
                }
            }
        };
        bakeFin(true, dstDors, cache->dorsHPx[slot], cache->hasDorsal[slot]);
        bakeFin(false, dstAnal, cache->analHPx[slot], cache->hasAnal[slot]);
    }
    auto findFinUBounds = [](const uint32_t *src, bool present, float &uMinOut, float &uMaxOut) {
        if (!present) { uMinOut = 1.0f; uMaxOut = 0.0f; return; }
        int minTx = FinW, maxTx = -1;
        for (int ty = 0; ty < FinH; ++ty) {
            const uint32_t *row = src + ty * FinW;
            for (int tx = 0; tx < FinW; ++tx) {
                if ((row[tx] & 0xF0000u) != 0u) {
                    if (tx < minTx) minTx = tx;
                    if (tx > maxTx) maxTx = tx;
                }
            }
        }
        if (maxTx >= minTx) {
            uMinOut = std::max(0.0f, float(minTx - 2) / float(FinW));
            uMaxOut = std::min(1.0f, float(maxTx + 3) / float(FinW));
        } else {
            uMinOut = 1.0f; uMaxOut = 0.0f;
        }
    };
    findFinUBounds(dstDors, cache->hasDorsal[slot], cache->dorsUMin[slot], cache->dorsUMax[slot]);
    findFinUBounds(dstAnal, cache->hasAnal[slot], cache->analUMin[slot], cache->analUMax[slot]);
    // 4. Build 2x2 Box-Filtered 1x Live-Tank Mipmaps BEFORE HD bilinear fringe dilation!
    // (Gives exact 4x supersampled analytical edge AA without double-dilating fin silhouettes!)
    {
        uint16_t *dstSkinMip = cache->skinMip[slot];
        for (int my = 0; my < SkinMipH; ++my) {
            const uint16_t *r0 = dstSkin + (my * 2) * SkinW;
            const uint16_t *r1 = r0 + SkinW;
            for (int mx = 0; mx < SkinMipW; ++mx) {
                const int sx = mx * 2;
                const uint32_t s = packRgb565(r0[sx]) + packRgb565(r0[sx + 1]) +
                                   packRgb565(r1[sx]) + packRgb565(r1[sx + 1]) + 0x00401002u;
                const uint32_t m = (s >> 2) & 0x07E0F81Fu;
                dstSkinMip[my * SkinMipW + mx] = uint16_t(m | (m >> 16));
            }
        }
        auto downsampleFin = [](const uint32_t *src, int sw, int sh, uint32_t *dst) {
            const int mw = sw >> 1, mh = sh >> 1;
            for (int my = 0; my < mh; ++my) {
                const uint32_t *r0 = src + (my * 2) * sw;
                const uint32_t *r1 = r0 + sw;
                for (int mx = 0; mx < mw; ++mx) {
                    const int sx = mx * 2;
                    const uint32_t t[4] = {r0[sx], r0[sx + 1], r1[sx], r1[sx + 1]};
                    unsigned aSum = 0u, inkCnt = 0u, visCnt = 0u, pSum = 0u;
                    unsigned rSum = 0u, gSum = 0u, bSum = 0u;
                    for (int k = 0; k < 4; ++k) {
                        const unsigned a = (t[k] >> 16) & 15u;
                        aSum += a;
                        if (a >= 2u) {
                            const uint16_t c = uint16_t(t[k]);
                            rSum += (c >> 11) & 31u;
                            gSum += (c >> 5) & 63u;
                            bSum += c & 31u;
                            pSum += (t[k] >> 21) & 0xFFu;
                            if ((t[k] >> 20) & 1u) ++inkCnt;
                            ++visCnt;
                        }
                    }
                    const unsigned avgA = (aSum + 2u) >> 2;
                    if (avgA == 0u || visCnt == 0u) {
                        dst[my * mw + mx] = 0u;
                    } else {
                        const uint32_t r5 = (rSum + (visCnt >> 1)) / visCnt;
                        const uint32_t g6 = (gSum + (visCnt >> 1)) / visCnt;
                        const uint32_t b5 = (bSum + (visCnt >> 1)) / visCnt;
                        const uint16_t avgCol = uint16_t((r5 << 11) | (g6 << 5) | b5);
                        const uint32_t avgP = (pSum + (visCnt >> 1)) / visCnt;
                        const uint32_t inkBit = (inkCnt * 2u >= visCnt) ? (1u << 20) : 0u;
                        dst[my * mw + mx] = uint32_t(avgCol) | (avgA << 16) | inkBit | ((avgP & 0xFFu) << 21);
                    }
                }
            }
        };
        if (id != 20) downsampleFin(dstTail, TailW, TailH, cache->tailMip[slot]);
        if (cache->hasDorsal[slot]) downsampleFin(dstDors, FinW, FinH, cache->dorsalMip[slot]);
        if (cache->hasAnal[slot])   downsampleFin(dstAnal, FinW, FinH, cache->analMip[slot]);
    }
    if (id != 20)               dilateFinBorderColors(dstTail, TailW, TailH, true, false);
    if (cache->hasDorsal[slot]) dilateFinBorderColors(dstDors, FinW, FinH, false, true);
    if (cache->hasAnal[slot])   dilateFinBorderColors(dstAnal, FinW, FinH, false, true);
}
static void ensureTurtleShell() {
    ensureNzLut();
    BodySkinCache *cache = getSkinCache();
    if (!cache || cache->turtleReady) return;
    cache->turtleReady = true;
    // Rich hand-painted 96x96 storybook emerald Voronoi scutes: deep forest grooves + crisp warm golden-cream hexagonal borders!
    const uint16_t shellGroove = f3Rgb(32, 92, 56);   // Deep forest-emerald recessed scute seam
    const uint16_t shellBorder = f3Rgb(228, 240, 152);// Crisp warm golden-cream hexagonal plate rim (sea-turtle.png!)
    const uint16_t shellBase   = f3Rgb(56, 158, 92);  // Lush storybook emerald-jade plate interior
    const uint16_t shellCrown  = f3Rgb(134, 216, 120);// Sunlit warm chartreuse-mint scute pillow crown
    const uint16_t rimDark     = f3Rgb(44, 122, 74);  // Marginal skirt shadow
    const uint16_t rimLight    = f3Rgb(186, 224, 134);// Warm golden-lime marginal skirt highlight

    // 11 honeycomb-staggered anatomical sea-turtle carapace plates: 3 central vertebral + 8 lateral costal scutes
    static constexpr float seeds[11][2] = {
        {-0.48f,  0.00f}, { 0.00f,  0.00f}, { 0.48f,  0.00f},
        {-0.64f, -0.46f}, {-0.22f, -0.46f}, { 0.22f, -0.46f}, { 0.64f, -0.46f},
        {-0.64f,  0.46f}, {-0.22f,  0.46f}, { 0.22f,  0.46f}, { 0.64f,  0.46f},
    };

    for (int iz = 0; iz < ShellDim; ++iz) {
        const float lz = ((float(iz) + 0.5f) / float(ShellDim)) * 2.0f - 1.0f;
        for (int ix = 0; ix < ShellDim; ++ix) {
            const float lx = ((float(ix) + 0.5f) / float(ShellDim)) * 2.0f - 1.0f;
            const float r = sqrtf(lx * lx + lz * lz);
            const unsigned grain = ((unsigned(ix) * 73u + unsigned(iz) * 139u) ^ (unsigned(ix) * 19u)) & 15u;

            uint16_t col = shellBase;
            int8_t bev = 0;

            if (r > 0.85f) {
                // Distinct segmented golden-lime marginal skirt ring tight around carapace perimeter!
                const float ang = atan2f(lz, lx);
                const float seg = fabsf(sinf(ang * 6.0f)); // 12 neat marginal plates
                if (r < 0.875f || seg < 0.10f) {
                    col = shellGroove; bev = -8;
                } else if (r < 0.915f || seg < 0.21f) {
                    col = shellBorder; bev = 6;
                } else if (r > 0.960f) {
                    col = rimDark; bev = -2;
                } else {
                    col = (grain > 10u) ? shellBorder : rimLight;
                    bev = 5;
                }
            } else {
                float d1 = 99.0f, d2 = 99.0f;
                for (int k = 0; k < 11; ++k) {
                    const float dx = lx - seeds[k][0];
                    const float dz = lz - seeds[k][1];
                    const float d = sqrtf(dx * dx + dz * dz);
                    if (d < d1) { d2 = d1; d1 = d; }
                    else if (d < d2) { d2 = d; }
                }
                const float edge = d2 - d1;
                if (edge < 0.028f) {
                    col = shellGroove; bev = -9;
                } else if (edge < 0.072f) {
                    col = shellBorder; bev = 7;
                } else {
                    // Gently domed scute pillow: rich mossy-emerald with warm sunlit chartreuse crown!
                    const float domeT = clampf(1.0f - d1 * 2.75f + (float(grain) - 7.5f) * 0.018f, 0.0f, 1.0f);
                    col = lerp565Fast(shellBase, shellCrown, static_cast<unsigned>(domeT * 15.0f + 0.5f));
                    bev = int8_t(2 + int(domeT * 6.0f));
                }
            }
            cache->turtleShell[iz * ShellDim + ix] = col;
            cache->turtleBevel[iz * ShellDim + ix] = bev;
        }
    }
    // 48x48 2x2 box-filtered mipmap for 1x live-tank Sea Turtle (4x smaller -> fits inside 32 KB D-Cache!)
    for (int mz = 0; mz < ShellMipDim; ++mz) {
        const uint16_t *r0 = cache->turtleShell + (mz * 2) * ShellDim;
        const uint16_t *r1 = r0 + ShellDim;
        const int8_t *b0 = cache->turtleBevel + (mz * 2) * ShellDim;
        const int8_t *b1 = b0 + ShellDim;
        for (int mx = 0; mx < ShellMipDim; ++mx) {
            const int sx = mx * 2;
            const uint32_t s = packRgb565(r0[sx]) + packRgb565(r0[sx + 1]) +
                               packRgb565(r1[sx]) + packRgb565(r1[sx + 1]) + 0x00401002u;
            const uint32_t m = (s >> 2) & 0x07E0F81Fu;
            cache->turtleShellMip[mz * ShellMipDim + mx] = uint16_t(m | (m >> 16));
            cache->turtleBevelMip[mz * ShellMipDim + mx] = int8_t((int(b0[sx]) + int(b0[sx + 1]) + int(b1[sx]) + int(b1[sx + 1])) >> 2);
        }
    }
}

// Cute calm-state low triangular coral-pink/cream silhouette spikes for Coral Puffer (#13, matching coral-puffer.png!)
static constexpr float CoralNubDirs[12][3] = {
    { 0.00f, -1.00f,  0.00f}, { 0.00f,  1.00f,  0.00f},
    { 0.56f, -0.68f,  0.47f}, { 0.56f, -0.68f, -0.47f},
    {-0.54f, -0.68f,  0.49f}, {-0.54f, -0.68f, -0.49f},
    { 0.52f,  0.68f,  0.51f}, { 0.52f,  0.68f, -0.51f},
    {-0.54f,  0.66f,  0.52f}, {-0.54f,  0.66f, -0.52f},
    {-0.78f, -0.28f,  0.56f}, {-0.78f, -0.28f, -0.56f},
};

// Single-Pass Micro Z-Buffered 3D Calm Triangular Coral-Cream Spikes for Coral Puffer (#13, ZERO binary pop!)
__attribute__((noinline))
static void drawCoralRestingNubs3D(uint16_t *p, int cx, int cy, float ax, float by, float cz, float scale,
                                   float yawRad, float pitchRad, float rollRad,
                                   const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                   const Shade3DCtx &sc, MicroZBuf *zBuf) {
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);
    const float scNub = clampf(scale, 0.55f, 1.48f);
    const float reach = 2.65f * scNub;
    const float rBase = 2.05f * scNub;

    Shade3DCtx nubSc = sc;
    const uint16_t nubInk = applyTint(f3Rgb(166, 86, 102), rMap, gMap, bMap);
    nubSc.inkBotPack = packRgb565(nubInk);
    nubSc.inkTopPack = packRgb565(applyTint(f3Rgb(192, 114, 128), rMap, gMap, bMap));
    nubSc.shadePack = packRgb565(lerp565Fast(uint16_t(sc.shadePack | (sc.shadePack >> 16)),
                                             applyTint(f3Rgb(218, 126, 138), rMap, gMap, bMap), 10u));
    nubSc.bounceGain = std::max(sc.bounceGain, 0.55f);

    TriShaderParams nubSh{};
    nubSh.kind = TriShaderKind::Solid;
    nubSh.colA = applyTint(f3Rgb(252, 154, 162), rMap, gMap, bMap); // Plump mochi coral-pink base
    nubSh.colB = applyTint(f3Rgb(255, 242, 220), rMap, gMap, bMap); // Soft warm cream tip
    nubSh.specMul = 0.48f;
    nubSh.sssBase = 0.24f;
    nubSh.maxOutlineA = 16u;

    static constexpr float c3[3] = {1.0f, -0.5f, -0.5f};
    static constexpr float s3[3] = {0.0f,  0.866025f, -0.866025f};

    for (int i = 0; i < 12; ++i) {
        const float lx = CoralNubDirs[i][0], ly = CoralNubDirs[i][1], lz = CoralNubDirs[i][2];
        const float dpx = lx * cpitch + ly * spitch;
        const float dpy = -lx * spitch + ly * cpitch;
        const float dyx = dpx * cyaw - lz * syaw;
        const float dyz = dpx * syaw + lz * cyaw;
        float dwx = dyx * croll - dpy * sroll;
        float dwy = dyx * sroll + dpy * croll;
        float dwz = dyz;
        const float dL2 = dwx * dwx + dwy * dwy + dwz * dwz;
        if (dL2 > 1e-6f) { const float iD = invSqrtFast(dL2); dwx *= iD; dwy *= iD; dwz *= iD; }
        // Keep the serene front coral face spotless!
        if (dwz > 0.22f && lx > 0.36f && fabsf(ly) < 0.56f) continue;

        const float bx0 = lx * ax * 0.88f, by0 = ly * by * 0.88f, bz0 = lz * cz * 0.88f;
        const float bpx = bx0 * cpitch + by0 * spitch;
        const float bpy = -bx0 * spitch + by0 * cpitch;
        const float byx = bpx * cyaw - bz0 * syaw;
        const float byz = bpx * syaw + bz0 * cyaw;
        const float bwx = byx * croll - bpy * sroll;
        const float bwy = byx * sroll + bpy * croll;
        const float bwz = byz;
        // Skip spikes completely hidden behind the opaque ellipsoid body!
        if (bwz < -0.35f * cz && dwz < -0.25f) continue;

        float ux = 0.0f, uy = 0.0f, uz = 0.0f;
        if (fabsf(dwy) < 0.85f) { ux = dwz; uy = 0.0f; uz = -dwx; }
        else { ux = 0.0f; uy = -dwz; uz = dwy; }
        const float uL2 = ux * ux + uy * uy + uz * uz;
        if (uL2 > 1e-6f) { const float iU = invSqrtFast(uL2); ux *= iU; uy *= iU; uz *= iU; }
        else { ux = 1.0f; uy = 0.0f; uz = 0.0f; }
        const float vx = dwy * uz - dwz * uy;
        const float vy = dwz * ux - dwx * uz;
        const float vz = dwx * uy - dwy * ux;

        const float baseAo = clampf(0.18f - dwz * 0.12f, 0.0f, 0.28f);
        TriVert3D bV[3];
        for (int k = 0; k < 3; ++k) {
            const float ox = c3[k] * ux + s3[k] * vx;
            const float oy = c3[k] * uy + s3[k] * vy;
            const float oz = c3[k] * uz + s3[k] * vz;
            bV[k] = {float(cx) + bwx + ox * rBase, float(cy) + bwy + oy * rBase,
                     0.0f, 0.0f, ox * 0.84f + dwx * 0.54f, oy * 0.84f + dwy * 0.54f, oz * 0.84f + dwz * 0.54f,
                     baseAo, bwz + oz * rBase};
        }
        const TriVert3D tipV = {
            float(cx) + bwx + dwx * reach, float(cy) + bwy + dwy * reach,
            1.0f, 0.0f, dwx, dwy, dwz, 0.02f, bwz + dwz * reach
        };
        for (int k = 0; k < 3; ++k) {
            const int kn = (k + 1) % 3;
            if (bV[k].nz + bV[kn].nz + tipV.nz < -0.45f) continue;
            rasterTri3D(p, bV[k], bV[kn], tipV, nubSc, nubSh, zBuf, true, 40, 0.20f);
        }
    }
}

static constexpr float PufferSpineDirs[14][3] = {
    { 0.00f, -1.00f,  0.00f}, { 0.00f,  1.00f,  0.00f},
    { 0.00f,  0.00f,  1.00f}, { 0.00f,  0.00f, -1.00f},
    { 0.56f, -0.62f,  0.55f}, { 0.56f, -0.62f, -0.55f},
    { 0.56f,  0.62f,  0.55f}, { 0.56f,  0.62f, -0.55f},
    {-0.56f, -0.62f,  0.55f}, {-0.56f, -0.62f, -0.55f},
    {-0.56f,  0.62f,  0.55f}, {-0.56f,  0.62f, -0.55f},
    {-0.88f, -0.34f,  0.33f}, {-0.88f,  0.34f, -0.33f},
};

// Single-Pass True Z-Buffered 3D Conical Puffer Spines (via unified rasterTri3D + MicroZBuf, ZERO binary pop & ZERO libm!)
__attribute__((noinline))
static void drawPufferSpines3D(uint16_t *p, int cx, int cy, float ax, float by, float cz, float puffAmt,
                               float yawRad, float pitchRad, float rollRad,
                               const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                               const Shade3DCtx &sc, MicroZBuf *zBuf, bool hdSpine = false) {
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);
    const float scSp = clampf(ax * (1.0f / 16.0f), 0.55f, 1.35f);
    const float reach = (3.2f + puffAmt * 3.8f) * scSp;
    const float rBase = (2.15f + puffAmt * 0.65f) * scSp;

    Shade3DCtx spSc = sc;
    const uint16_t spInk = applyTint(f3Rgb(146, 98, 62), rMap, gMap, bMap);
    spSc.inkBotPack = packRgb565(spInk);
    spSc.inkTopPack = packRgb565(applyTint(f3Rgb(176, 128, 86), rMap, gMap, bMap));
    spSc.shadePack = packRgb565(lerp565Fast(uint16_t(sc.shadePack | (sc.shadePack >> 16)),
                                            applyTint(f3Rgb(208, 162, 114), rMap, gMap, bMap), 11u));
    spSc.bouncePack = packRgb565(applyTint(f3Rgb(255, 236, 188), rMap, gMap, bMap));
    spSc.bounceGain = std::max(sc.bounceGain, 0.78f);

    TriShaderParams spSh{};
    spSh.kind = TriShaderKind::Solid;
    spSh.colA = applyTint(f3Rgb(255, 248, 224), rMap, gMap, bMap);
    spSh.colB = applyTint(puffAmt > 1.05f ? f3Rgb(255, 210, 158) : f3Rgb(255, 234, 188), rMap, gMap, bMap);
    spSh.specMul = 0.55f;
    spSh.sssBase = 0.26f;
    spSh.maxOutlineA = 16u;

    static constexpr float c3[3] = {1.0f, -0.5f, -0.5f};
    static constexpr float s3[3] = {0.0f,  0.866025f, -0.866025f};

    for (int s = 0; s < 14; ++s) {
        const float lx = PufferSpineDirs[s][0], ly = PufferSpineDirs[s][1], lz = PufferSpineDirs[s][2];
        // Rotate unit spine direction into world space
        const float dpx = lx * cpitch + ly * spitch;
        const float dpy = -lx * spitch + ly * cpitch;
        const float dyx = dpx * cyaw - lz * syaw;
        const float dyz = dpx * syaw + lz * cyaw;
        // Pure orthogonal rotation preserves unit length of PufferSpineDirs[s] (zero redundant invSqrtFast!)
        const float dwx = dyx * croll - dpy * sroll;
        const float dwy = dyx * sroll + dpy * croll;
        const float dwz = dyz;

        // Base anchor firmly seated on ellipsoid surface (0.86x -> zero floating gap!)
        const float bx0 = lx * ax * 0.86f, by0 = ly * by * 0.86f, bz0 = lz * cz * 0.86f;
        const float bpx = bx0 * cpitch + by0 * spitch;
        const float bpy = -bx0 * spitch + by0 * cpitch;
        const float byx = bpx * cyaw - bz0 * syaw;
        const float byz = bpx * syaw + bz0 * cyaw;
        const float bwx = byx * croll - bpy * sroll;
        const float bwy = byx * sroll + bpy * croll;
        const float bwz = byz;
        if (bwz < (hdSpine ? -0.42f : -0.18f) * cz && dwz < (hdSpine ? -0.30f : -0.15f)) continue;

        // Orthonormal tangent basis (U, V) perpendicular to spine axis D
        float ux = 0.0f, uy = 0.0f, uz = 0.0f;
        if (fabsf(dwy) < 0.85f) { ux = dwz; uy = 0.0f; uz = -dwx; }
        else { ux = 0.0f; uy = -dwz; uz = dwy; }
        const float uL2 = ux * ux + uy * uy + uz * uz;
        if (uL2 > 1e-6f) { const float iU = invSqrtFast(uL2); ux *= iU; uy *= iU; uz *= iU; }
        else { ux = 1.0f; uy = 0.0f; uz = 0.0f; }
        const float vx = dwy * uz - dwz * uy;
        const float vy = dwz * ux - dwx * uz;
        const float vz = dwx * uy - dwy * ux;

        const float baseAo = clampf(0.16f - dwz * 0.14f, 0.0f, 0.28f);
        const TriVert3D tipV = {
            float(cx) + bwx + dwx * reach, float(cy) + bwy + dwy * reach,
            1.0f, 0.0f, dwx, dwy, dwz, 0.02f, bwz + dwz * reach
        };
        if (!hdSpine) {
            // Live-tank 2-face camera-aligned 3D spine wedge (33% fewer triangles, crisp identical spiky silhouette!)
            const float sLen2 = dwx * dwx + dwy * dwy;
            float sxN = 0.0f, syN = 1.0f;
            if (sLen2 > 0.01f) { const float invS = invSqrtFast(sLen2); sxN = -dwy * invS; syN = dwx * invS; }
            const float fNx = dwx * 0.45f, fNy = dwy * 0.45f, fNz = std::max(0.35f, dwz * 0.45f + 0.78f);
            const TriVert3D vL = {float(cx) + bwx + sxN * rBase, float(cy) + bwy + syN * rBase,
                                  0.0f, 0.0f, sxN * 0.80f + dwx * 0.45f, syN * 0.80f + dwy * 0.45f, dwz * 0.45f + 0.35f, baseAo, bwz};
            const TriVert3D vC = {float(cx) + bwx, float(cy) + bwy,
                                  0.0f, 0.0f, fNx, fNy, fNz, baseAo * 0.7f, bwz + rBase * 0.65f};
            const TriVert3D vR = {float(cx) + bwx - sxN * rBase, float(cy) + bwy - syN * rBase,
                                  0.0f, 0.0f, -sxN * 0.80f + dwx * 0.45f, -syN * 0.80f + dwy * 0.45f, dwz * 0.45f + 0.35f, baseAo, bwz};
            rasterTri3D(p, vL, vC, tipV, spSc, spSh, zBuf, true, 48, 0.20f);
            rasterTri3D(p, vC, vR, tipV, spSc, spSh, zBuf, true, 48, 0.20f);
        } else {
            TriVert3D bV[3];
            for (int k = 0; k < 3; ++k) {
                const float ox = c3[k] * ux + s3[k] * vx;
                const float oy = c3[k] * uy + s3[k] * vy;
                const float oz = c3[k] * uz + s3[k] * vz;
                const float bnx = ox * 0.86f + dwx * 0.50f;
                const float bny = oy * 0.86f + dwy * 0.50f;
                const float bnz = oz * 0.86f + dwz * 0.50f;
                bV[k] = {float(cx) + bwx + ox * rBase, float(cy) + bwy + oy * rBase,
                         0.0f, 0.0f, bnx, bny, bnz, baseAo, bwz + oz * rBase};
            }
            for (int k = 0; k < 3; ++k) {
                const int kn = (k + 1) % 3;
                if (bV[k].nz + bV[kn].nz + tipV.nz < -0.45f) continue;
                rasterTri3D(p, bV[k], bV[kn], tipV, spSc, spSh, zBuf, true, 48, 0.20f);
            }
        }
    }
}

// Exact Pass-2 Rounded Pillow-Cube Surface Transform (frontPitch -> yaw -> screenTilt)!
// Locks #18 Yellow Boxfish eyes, rosy cheeks & coral duck-lips 100% onto the cube surface at ALL yaw/pitch/roll!
static inline void rotBoxSurfPx(float qx, float qyP, float qz,
                                float ax, float by, float cz,
                                float cFP, float sFP, float cyaw, float syaw, float cTilt, float sTilt,
                                float &wxOut, float &wyOut, float &wzOut) {
    const float qxRaw = qx * cFP + qyP * sFP;
    const float qy    = -qx * sFP + qyP * cFP;
    const float bx = qxRaw * ax, by0 = qy * by, bz = qz * cz;
    const float lxScr = bx * cyaw - bz * syaw;
    const float wzHit = bx * syaw + bz * cyaw;
    wxOut = lxScr * cTilt - by0 * sTilt;
    wyOut = lxScr * sTilt + by0 * cTilt;
    wzOut = wzHit * cFP + by0 * (sFP * syaw);
}

// Zero-Wait Internal IRAM Fast 1x Live-Tank Ellipsoid Body Renderer (15 of 16 bilateral fish + all babies!)
// Eliminates 16 KB L1 I-Cache thrashing + steps screen coords linearly with zero per-pixel int->float conversions!
struct Body1xParams {
    const uint16_t *skinTex;
    const uint8_t *rMap, *gMap, *bMap;
    int cx, drawY, iBoundX, iBoundY;
    unsigned id, fogA16;
    int causticPhaseI;
    bool hasTilt, hasSpineFlex;
    float cTilt, sTilt, invRx, invRy, ca, sa, cFP, sFP;
    float zMulNx, zMulNz, flexScrX, flexScrY, flexWz, flexSlopeN, rearTaper;
    float Lx, Ly, Lz, Hx, Hy, Hz;
    float keyGain, shadeGain, specGain, bounceGain, causticGain, neonNightGlow;
    uint32_t rimPack, specPack, causticPack, shadePack, bouncePack, fogPack, inkBotPack, inkTopPack;
    uint32_t neonGlowPack, neonRedPack;
};

// ZERO-FLOAT, ZERO-SPILL Pure-Integer Q12 Internal IRAM 1x Live-Tank Ellipsoid Body Renderer!
// (~1.1 KB IRAM vs 3.3 KB + 184 spills -> 4x faster on Xtensa LX7 with 0 l32r/wfr/trunc.s per pixel!)
static AQ_IRAM __attribute__((noinline))
void drawBodyEllipsoid1x(uint16_t *p, const Body1xParams &bp, MicroZBuf &zBuf) {
    const int cx = bp.cx, drawY = bp.drawY, iBoundX = bp.iBoundX, iBoundY = bp.iBoundY;
    const unsigned id = bp.id, fogA16 = bp.fogA16;
    const bool hasTilt = bp.hasTilt, hasSpineFlex = bp.hasSpineFlex;
    const bool hasAngelOrGour = (id == 8u || id == 4u);
    const bool hasCaust = (bp.causticGain > 0.05f);
    const bool hasBounce = (bp.bounceGain > 0.02f);
    const bool hasNeon = (bp.neonNightGlow > 0.01f);
    const bool softPastelOut = (id == 2u || id == 5u || id == 8u || id == 11u || id == 19u);
    const uint32_t rimTopQ4 = (id == 2u) ? 152u : (softPastelOut ? 164u : 200u);
    const uint32_t rimBotQ4 = (id == 2u) ? 184u : (softPastelOut ? 196u : 228u);
    const uint16_t *const skinTex = bp.skinTex;
    const uint8_t *const rMap = bp.rMap, *const gMap = bp.gMap, *const bMap = bp.bMap;

    const int zOx = zBuf.data ? zBuf.ox : 0;
    const int zOy = zBuf.data ? zBuf.oy : 0;
    const int zW  = zBuf.data ? zBuf.w  : 0;
    const int zH  = zBuf.data ? zBuf.h  : 0;
    int16_t *const zData = zBuf.data;

    // Precompute ALL Q12 / Q8 integer constants ONCE per fish (zero floats inside pixel loop!)
    const int32_t invRxQ12 = int32_t(bp.invRx * 4096.0f + 0.5f);
    const int32_t invRyQ12 = int32_t(bp.invRy * 4096.0f + 0.5f);
    const int32_t dNxDxQ12 = int32_t((hasTilt ? bp.cTilt : 1.0f) * bp.invRx * 4096.0f);
    const int32_t dNyDxQ12 = int32_t((hasTilt ? -bp.sTilt : 0.0f) * bp.invRy * 4096.0f);
    const int32_t caQ12 = int32_t(bp.ca * 4096.0f), saQ12 = int32_t(bp.sa * 4096.0f);
    const int32_t cFPQ12 = int32_t(bp.cFP * 4096.0f), sFPQ12 = int32_t(bp.sFP * 4096.0f);
    const bool hasFP = (cFPQ12 != 4096 || sFPQ12 != 0);
    const int32_t zMulNxQ6 = int32_t(bp.zMulNx * 64.0f), zMulNzQ6 = int32_t(bp.zMulNz * 64.0f);
    const int32_t flexNxQ12 = hasSpineFlex ? int32_t(bp.flexScrX * bp.invRx * 4096.0f) : 0;
    const int32_t flexNyQ12 = hasSpineFlex ? int32_t(bp.flexScrY * bp.invRy * 4096.0f) : 0;
    const int32_t flexWzQ6  = hasSpineFlex ? int32_t(bp.flexWz * 64.0f) : 0;
    const int32_t flexSlQ12 = hasSpineFlex ? int32_t(bp.flexSlopeN * 0.45f * 4096.0f) : 0;
    const int32_t rearTapQ12 = int32_t(bp.rearTaper * 4096.0f);
    const int32_t LxQ12 = int32_t(bp.Lx * 4096.0f), LyQ12 = int32_t(bp.Ly * 4096.0f), LzQ12 = int32_t(bp.Lz * 4096.0f);
    const int32_t HxQ12 = int32_t(bp.Hx * 4096.0f), HyQ12 = int32_t(bp.Hy * 4096.0f), HzQ12 = int32_t(bp.Hz * 4096.0f);
    const int32_t keyKQ8    = int32_t(bp.keyGain * (0.62f * 5.8f * 256.0f));
    const int32_t shadeKQ8  = int32_t(bp.shadeGain * (0.82f * 8.4f * 256.0f));
    const int32_t specKQ8   = int32_t(bp.specGain * (1.25f * 4.4f * 256.0f));
    const int32_t caustKQ8  = int32_t(bp.causticGain * (0.56f * 256.0f));
    const int32_t bounceKQ8 = int32_t(bp.bounceGain * (1.42f * 6.5f * 256.0f));
    const int32_t neonKQ8   = hasNeon ? int32_t(bp.neonNightGlow * 256.0f) : 0;

    const uint32_t topFogP = (fogA16 > 0u) ? (((bp.inkTopPack * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu) : bp.inkTopPack;
    const uint32_t botFogP = (fogA16 > 0u) ? (((bp.inkBotPack * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu) : bp.inkBotPack;
    const uint16_t inkTopOut = uint16_t(topFogP | (topFogP >> 16));
    const uint16_t inkBotOut = uint16_t(botFogP | (botFogP >> 16));
    const bool simpleSpan = (!hasTilt && !hasSpineFlex && !hasAngelOrGour && rearTapQ12 <= 40);
    const int32_t rxApprox = int32_t(fastRecip(bp.invRx) + 0.5f);
    static constexpr int32_t kBayerQ8[4] = {32, 96, 160, 224};

    for (int dy = -iBoundY; dy <= iBoundY; ++dy) {
        const int sy = drawY + dy;
        if (sy < 26 || sy >= H) continue;
        int rowLimX = iBoundX;
        if (simpleSpan) {
            const int32_t nyR = dy * invRyQ12;
            const int32_t ny2R = (nyR * nyR) >> 12;
            if (ny2R > 4424) continue;
            const int32_t remX = 4424 - ny2R;
            const int lutX = (remX >= 4096) ? 0 : std::min(256, int((4096 - remX) >> 4));
            rowLimX = std::min(iBoundX, int((int32_t(gNzLutQ12[lutX]) * rxApprox) >> 12) + 2);
        }
        const int dxStart = std::max(-rowLimX, -cx);
        const int dxEnd   = std::min(rowLimX, W - 1 - cx);
        if (dxStart > dxEnd) continue;
        uint16_t *dstRow = p + sy * W;
        const int zLy = sy - zOy;
        int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
        const int syBit = (sy & 1);

        int32_t nxBase = hasTilt
            ? int32_t((float(dxStart) * bp.cTilt + float(dy) * bp.sTilt) * bp.invRx * 4096.0f)
            : (dxStart * invRxQ12);
        int32_t nyBase = hasTilt
            ? int32_t((-float(dxStart) * bp.sTilt + float(dy) * bp.cTilt) * bp.invRy * 4096.0f)
            : (dy * invRyQ12);

        for (int dx = dxStart; dx <= dxEnd; ++dx, nxBase += dNxDxQ12, nyBase += dNyDxQ12) {
            const int sx = cx + dx;
            int32_t nxQ = nxBase, nyQ = nyBase;
            int32_t wzFlexQ6 = 0, nFlexQ12 = 0;
            if (hasSpineFlex) {
                const int32_t uxPre = (nxBase * caQ12) >> 12;
                if (uxPre < 0) {
                    const int32_t tF = std::min<int32_t>(4096, -uxPre);
                    const int32_t fC = (tF * tF) >> 12;
                    nxQ -= (flexNxQ12 * fC) >> 12;
                    nyQ -= (flexNyQ12 * fC) >> 12;
                    wzFlexQ6 = (flexWzQ6 * fC) >> 12;
                    nFlexQ12 = (flexSlQ12 * tF) >> 12;
                }
            }
            const int32_t nx2 = (nxQ * nxQ) >> 12;
            if (nx2 > 4588) continue;

            if (hasAngelOrGour || rearTapQ12 > 40) {
                const int32_t uxApprox = (nxQ * caQ12) >> 12;
                if (hasAngelOrGour && ((id == 8u && uxApprox > 164) || (id == 4u && uxApprox > 655))) {
                    const int32_t uS = (id == 8u) ? 164 : 655;
                    const int32_t st = std::min<int32_t>(4096, ((uxApprox - uS) * ((id == 8u) ? 4267 : 4876)) >> 12);
                    const int32_t eS = std::min<int32_t>(1556, (((id == 8u) ? 1434 : 983) * ((st * st) >> 12)) >> 12);
                    const int32_t e2 = (eS * eS) >> 12;
                    nyQ = (nyQ * (4096 + eS + e2 + ((e2 * eS) >> 12))) >> 12;
                } else if (rearTapQ12 > 40 && uxApprox < -410) {
                    const int32_t rt = ((-uxApprox - 410) * 4551) >> 12;
                    const int32_t e = std::min<int32_t>(1843, (rearTapQ12 * ((rt * rt) >> 12)) >> 12);
                    const int32_t e2 = (e * e) >> 12;
                    nyQ = (nyQ * (4096 + e + e2 + ((e2 * e) >> 12))) >> 12;
                }
            }
            const int32_t ny2 = (nyQ * nyQ) >> 12;
            const int32_t rShape = nx2 + ny2;
            if (rShape > 4424) continue;

            const bool zInX = (zRow != nullptr && unsigned(sx - zOx) < unsigned(zW));
            if (rShape > 3564) {
                if (zInX && rShape <= 4055) {
                    const int16_t zSil = static_cast<int16_t>(((nxQ * zMulNxQ6) >> 12) + wzFlexQ6);
                    if (zSil > zRow[sx]) zRow[sx] = zSil;
                }
                const bool topEdge = (nyQ < -737);
                const uint32_t covQ8 = std::min<uint32_t>(256u, uint32_t((4424 - rShape) * 1970) >> 12);
                const unsigned edgeA = (covQ8 * (topEdge ? rimTopQ4 : rimBotQ4) + 2048u) >> 12;
                if (edgeA > 0u) blendPixel(dstRow[sx], topEdge ? inkTopOut : inkBotOut, edgeA);
                continue;
            }
            const int32_t nzQ = int32_t(gNzLutQ12[std::min(256, int(rShape >> 4))]);
            if (zInX) {
                const int16_t zPx = static_cast<int16_t>(((nxQ * zMulNxQ6 + nzQ * zMulNzQ6) >> 12) + wzFlexQ6);
                if (zPx > zRow[sx]) zRow[sx] = zPx;
            }
            const int32_t uxQ = (nxQ * caQ12 + nzQ * saQ12) >> 12;
            const int32_t uxLoc = hasFP ? ((uxQ * cFPQ12 - nyQ * sFPQ12) >> 12) : uxQ;
            const int32_t uyLoc = hasFP ? ((uxQ * sFPQ12 + nyQ * cFPQ12) >> 12) : nyQ;
            if (nFlexQ12 != 0) nxQ = std::max<int32_t>(-4096, std::min<int32_t>(4096, nxQ + nFlexQ12));

            // 1-tap 48x48 box-filtered mipmap lookup: (24.0 + 22.5625 * u) -> pure shift!
            const int u0 = std::min(SkinMipW - 1, std::max(0, int((98304 + ((uxLoc * 2888) >> 7)) >> 12)));
            const int v0 = std::min(SkinMipH - 1, std::max(0, int((98304 + ((uyLoc * 2888) >> 7)) >> 12)));
            uint16_t col = skinTex[v0 * SkinMipW + u0];
            if (rMap) col = uint16_t((rMap[(col >> 11) & 31u] << 11) | (gMap[(col >> 5) & 63u] << 5) | bMap[col & 31u]);
            uint32_t s = packRgb565(col);

            const int32_t bdQ8 = kBayerQ8[(syBit * 3) ^ ((sx & 1) << 1)];
            const int32_t ndotl = (nxQ * LxQ12 + nyQ * LyQ12 + nzQ * LzQ12) >> 12;
            int32_t fresQ12 = 0;
            if (nyQ < 901) {
                const int32_t omz = 4096 - nzQ;
                const int32_t omz2 = (omz * omz) >> 12;
                const int32_t fY = std::max<int32_t>(0, std::min<int32_t>(3768, 1884 - ((nyQ * 2785) >> 12)));
                fresQ12 = (omz2 * ((fY * 2867) >> 12)) >> 12;
            }
            if (ndotl > 492) {
                int32_t daQ8 = std::min<int32_t>(1485, (((ndotl - 492) * keyKQ8) >> 12) + ((fresQ12 * 1098) >> 12));
                if (nyQ < 1024) {
                    const int32_t ndoth = (nxQ * HxQ12 + nyQ * HyQ12 + nzQ * HzQ12) >> 12;
                    if (ndoth > 3031) {
                        const int32_t sp2 = (ndoth * ndoth) >> 12;
                        const int32_t sp4 = (sp2 * sp2) >> 12;
                        const int32_t sp8 = (sp4 * sp4) >> 12;
                        daQ8 += std::min<int32_t>(1126, (sp8 * specKQ8) >> 12);
                    }
                }
                const unsigned da = std::min(8u, static_cast<unsigned>((daQ8 + bdQ8) >> 8));
                if (da > 0u) s = ((s * (16u - da) + bp.rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const int32_t saQ8 = std::min<int32_t>(1892, ((492 - ndotl) * shadeKQ8) >> 12);
                const unsigned saQ = std::min(8u, static_cast<unsigned>((saQ8 + bdQ8) >> 8));
                if (saQ > 0u) s = ((s * (16u - saQ) + bp.shadePack * saQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                if (fresQ12 > 573 && nyQ < 205) {
                    const unsigned fa = std::min(5u, static_cast<unsigned>((((fresQ12 * 1382) >> 12) + bdQ8) >> 8));
                    if (fa > 0u) s = ((s * (16u - fa) + bp.rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (hasCaust && nyQ < -737) {
                const unsigned c1 = unsigned((sx * 3 + sy * 2 + bp.causticPhaseI) >> 1) & 63u;
                const unsigned c2 = unsigned((sx * 2 - sy * 3 - (bp.causticPhaseI >> 1)) >> 1) & 63u;
                const int32_t cw = int32_t((unsigned(kCausticLut[c1]) * unsigned(kCausticLut[c2])) >> 4);
                if (cw > 2) {
                    const unsigned caQ = std::min(5u, static_cast<unsigned>(((cw * ((-nyQ - 737) * caustKQ8 >> 12)) + bdQ8) >> 8));
                    if (caQ > 0u) s = ((s * (16u - caQ) + bp.causticPack * caQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (hasBounce && nyQ > 1147) {
                const unsigned ba = std::min(6u, static_cast<unsigned>(((((nyQ - 1147) * bounceKQ8) >> 12) + bdQ8) >> 8));
                if (ba > 0u) s = ((s * (16u - ba) + bp.bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (hasNeon) {
                const int32_t dCyan = std::abs(uyLoc + 1024);
                if (dCyan < 983) {
                    const int32_t band = std::min<int32_t>(4096, ((983 - dCyan) * 27307) >> 12);
                    const unsigned glA = std::min(14u, static_cast<unsigned>((((((band * neonKQ8) >> 12) * 3712) >> 8) + bdQ8) >> 8));
                    if (glA > 0u) s = ((s * (16u - glA) + bp.neonGlowPack * glA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                } else if (uxLoc < 1147 && uyLoc > 164 && uyLoc < 2540) {
                    const unsigned rGlA = std::min(8u, static_cast<unsigned>((((neonKQ8 * 1997) >> 8) + bdQ8) >> 8));
                    if (rGlA > 0u) s = ((s * (16u - rGlA) + bp.neonRedPack * rGlA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (rShape > 3359) {
                const unsigned irA = std::min(7u, static_cast<unsigned>(((rShape - 3359) * 140 + 2048) >> 12));
                if (irA > 0u) {
                    const uint32_t ip = (nyQ < -737) ? bp.inkTopPack : bp.inkBotPack;
                    s = ((s * (16u - irA) + ip * irA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }
}

// Lean Zero-Spill 1x Live-Tank Yellow Boxfish (#18) Pillow-Cube Body (replaces giant 6.3 KB HD Flash else-lambda -> ~3.8x faster!)
struct Boxy1xParams {
    const uint8_t *rMap, *gMap, *bMap;
    int cx, drawY, iBoundX, iBoundY;
    unsigned fogA16;
    bool hasTilt;
    float cTilt, sTilt, invRy;
    float ax, cz, cyaw, syaw, cFP, sFP;
    float boxAbsCy, boxAbsSy, boxHalfW, boxInvAx, boxInvCz, boxInvSy, boxInvCy, boxBevelR, boxInvBevelR, boxInvHalfW;
    float Lx, Ly, Lz, Hx, Hy, Hz;
    float keyGain, shadeGain, specGain, bounceGain;
    uint32_t rimPack, specPack, shadePack, bouncePack, fogPack, inkBotPack, inkTopPack;
};

static __attribute__((noinline)) void drawBoxyBody1x(uint16_t *p, const Boxy1xParams &bp, MicroZBuf &zBuf) {
    const uint8_t *const rMap = bp.rMap, *const gMap = bp.gMap, *const bMap = bp.bMap;
    const unsigned fogA16 = bp.fogA16;
    const uint32_t inkTopFog = (fogA16 > 0u)
        ? (((bp.inkTopPack * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu)
        : bp.inkTopPack;
    const uint32_t inkBotFog = (fogA16 > 0u)
        ? (((bp.inkBotPack * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu)
        : bp.inkBotPack;
    const uint16_t inkTopOut = uint16_t(inkTopFog | (inkTopFog >> 16));
    const uint16_t inkBotOut = uint16_t(inkBotFog | (inkBotFog >> 16));

    // Pre-tint constant marigold palette once per fish instead of per pixel!
    const auto tintConst = [&](uint16_t c) -> uint16_t {
        return rMap ? uint16_t((rMap[(c >> 11) & 31u] << 11) | (gMap[(c >> 5) & 63u] << 5) | bMap[c & 31u]) : c;
    };
    const uint16_t kBoxTop  = tintConst(f3Rgb(255, 246, 152));
    const uint16_t kBoxMid  = tintConst(f3Rgb(255, 214, 52));
    const uint16_t kBoxCrm  = tintConst(f3Rgb(255, 238, 188));
    const uint16_t kBoxNavy = tintConst(f3Rgb(34, 66, 112));
    const uint16_t kBoxChoc = tintConst(f3Rgb(138, 78, 42));

    // Split dots by face: 0..6 flank (aqz > 0.68), 7..8 rear (qx < -0.68) -> skips 100% of dots on front/top/bottom!
    static constexpr float kFlankDots[7][5] = {
        {-0.60f, -0.44f, 0.94f, 0.052f, 0.0f},
        {-0.16f, -0.50f, 0.94f, 0.044f, 1.0f},
        { 0.16f, -0.62f, 0.92f, 0.032f, 1.0f},
        {-0.48f,  0.14f, 0.94f, 0.048f, 1.0f},
        {-0.06f,  0.04f, 0.94f, 0.050f, 0.0f},
        {-0.58f,  0.54f, 0.94f, 0.042f, 0.0f},
        { 0.30f,  0.56f, 0.94f, 0.038f, 0.0f},
    };
    static constexpr float kRearDots[2][5] = {
        {-0.94f, -0.34f, 0.44f, 0.044f, 0.0f},
        {-0.94f,  0.34f, 0.44f, 0.042f, 1.0f},
    };
    static constexpr float kBay[4] = {0.125f, 0.625f, 0.875f, 0.375f};

    const int cx = bp.cx, drawY = bp.drawY;
    const int dyStart = std::max(-bp.iBoundY, 26 - drawY);
    const int dyEnd   = std::min( bp.iBoundY, H - 1 - drawY);
    const int dxStart = std::max(-bp.iBoundX, -cx);
    const int dxEnd   = std::min( bp.iBoundX, W - 1 - cx);
    const bool hasTilt = bp.hasTilt;
    const float maxAbsLx = bp.boxHalfW * 1.08f + 1.0f;
    const float keyK = bp.keyGain * (0.62f * 5.8f);
    const float shadeK = bp.shadeGain * (0.82f * 8.4f);
    const float specK = bp.specGain * (1.25f * 6.2f);
    const float bounceK = bp.bounceGain * (1.42f * 6.5f);
    const bool hasBounce = (bp.bounceGain > 0.02f);
    const int zOx = zBuf.data ? zBuf.ox : 0, zOy = zBuf.data ? zBuf.oy : 0;
    const int zW = zBuf.data ? zBuf.w : 0, zH = zBuf.data ? zBuf.h : 0;
    int16_t *const zData = zBuf.data;

    for (int dy = dyStart; dy <= dyEnd; ++dy) {
        const int sy = drawY + dy;
        uint16_t *const dstRow = p + sy * W;
        const int zLy = sy - zOy;
        int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
        const int bRow = (sy & 1) << 1;
        const float fDy = float(dy);
        for (int dx = dxStart; dx <= dxEnd; ++dx) {
            const float fDx = float(dx);
            const float lxScr = hasTilt ? (fDx * bp.cTilt + fDy * bp.sTilt) : fDx;
            const float absLx = fabsf(lxScr);
            if (absLx > maxAbsLx) continue;
            const float lyScr = hasTilt ? (-fDx * bp.sTilt + fDy * bp.cTilt) : fDy;
            const float qy = lyScr * bp.invRy;
            const float absQy = fabsf(qy);
            if (absQy > 1.12f) continue;

            const float qyC = std::min(1.0f, absQy);
            const float qxC = std::min(1.0f, absLx * bp.boxInvHalfW);
            const float puffH = bp.boxHalfW * (1.0f + 0.068f * (1.0f - qyC * qyC));
            const float puffV = 1.0f + 0.065f * (1.0f - qxC * qxC);
            const float eH = clampf((absLx - (puffH - bp.boxBevelR)) * bp.boxInvBevelR, 0.0f, 1.15f);
            const float eV = clampf((absQy - (puffV - 0.48f)) * (1.0f / 0.48f), 0.0f, 1.15f);
            const float rBox = eH * eH + eV * eV;
            if (rBox > 1.08f) continue;

            float tx0 = -1e4f, tx1 = 1e4f;
            if (bp.boxAbsSy > 1e-3f) {
                tx0 = (-bp.ax - lxScr * bp.cyaw) * bp.boxInvSy;
                tx1 = ( bp.ax - lxScr * bp.cyaw) * bp.boxInvSy;
                if (tx0 > tx1) std::swap(tx0, tx1);
            }
            float tz0 = -1e4f, tz1 = 1e4f;
            if (bp.boxAbsCy > 1e-3f) {
                tz0 = (-bp.cz + lxScr * bp.syaw) * bp.boxInvCy;
                tz1 = ( bp.cz + lxScr * bp.syaw) * bp.boxInvCy;
                if (tz0 > tz1) std::swap(tz0, tz1);
            }
            const float tNear = std::max(tx0, tz0);
            const float tFar  = std::min(tx1, tz1);
            const float wzHit = (tFar >= tNear) ? tFar : (0.5f * (tNear + tFar));

            const int sx = cx + dx;
            const bool zInX = (zRow != nullptr && unsigned(sx - zOx) < unsigned(zW));
            if (rBox > 0.74f) {
                if (zInX && rBox <= 0.98f) {
                    const int16_t zSil = static_cast<int16_t>(clampf((wzHit - bp.boxBevelR * 0.30f) * 64.0f, -31000.0f, 31000.0f));
                    if (zSil > zRow[sx]) zRow[sx] = zSil;
                }
                const bool topEdge = (qy < -0.25f);
                const float cov = clampf((1.08f - rBox) * (1.0f / 0.19f), 0.0f, 1.0f);
                const unsigned edgeA = static_cast<unsigned>(cov * (topEdge ? 10.5f : 12.5f) + 0.5f);
                if (edgeA > 0u) blendPixel(dstRow[sx], topEdge ? inkTopOut : inkBotOut, edgeA);
                continue;
            }
            if (zInX) {
                const float wzPx = wzHit * bp.cFP + lyScr * (bp.sFP * bp.syaw) - bp.boxBevelR * 0.24f * rBox;
                const int16_t zPx = static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f));
                if (zPx > zRow[sx]) zRow[sx] = zPx;
            }

            const float qxRaw = clampf((lxScr * bp.cyaw + wzHit * bp.syaw) * bp.boxInvAx, -1.0f, 1.0f);
            const float qz = clampf((-lxScr * bp.syaw + wzHit * bp.cyaw) * bp.boxInvCz, -1.0f, 1.0f);
            const float qx = clampf(qxRaw * bp.cFP - qy * bp.sFP, -1.0f, 1.0f);
            const float qyP = clampf(qxRaw * bp.sFP + qy * bp.cFP, -1.0f, 1.0f);
            constexpr float kCore = 0.48f;
            const float lnx = (qx > kCore) ? (qx - kCore) : ((qx < -kCore) ? (qx + kCore) : (qx * 0.20f));
            const float lny = (qyP > kCore) ? (qyP - kCore) : ((qyP < -kCore) ? (qyP + kCore) : (qyP * 0.20f));
            const float lnz = (qz > kCore) ? (qz - kCore) : ((qz < -kCore) ? (qz + kCore) : (qz * 0.20f));
            const float nL2 = lnx * lnx + lny * lny + lnz * lnz;
            const float invNL = (nL2 > 1e-6f) ? invSqrtFast(nL2) : 1.0f;
            const float unx0 = lnx * invNL, uny0 = lny * invNL, unz = lnz * invNL;
            const float unx = unx0 * bp.cFP + uny0 * bp.sFP;
            const float uny = -unx0 * bp.sFP + uny0 * bp.cFP;
            const float nx = unx * bp.cyaw - unz * bp.syaw;
            const float ny = uny;
            const float nz = std::max(0.08f, unx * bp.syaw + unz * bp.cyaw);

            uint16_t bc = kBoxMid;
            if (qyP < -0.56f) {
                bc = lerp565Fast(kBoxTop, kBoxMid, static_cast<unsigned>(clampf((qyP + 0.88f) * 26.0f, 0.0f, 10.0f)));
            } else if (qyP > 0.66f && qx > -0.68f && qx < 0.72f) {
                bc = lerp565Fast(kBoxMid, kBoxCrm, static_cast<unsigned>(clampf((qyP - 0.66f) * 52.0f, 0.0f, 16.0f)));
            }
            const float aqz = fabsf(qz);
            if (qx < 0.54f && !(qx > 0.22f && qyP > -0.44f && qyP < 0.28f)) {
                if (aqz > 0.68f) {
                    for (int k = 0; k < 7; ++k) {
                        const float ddx = qx - kFlankDots[k][0];
                        if (fabsf(ddx) > 0.24f) continue;
                        const float ddy = qyP - kFlankDots[k][1];
                        const float ddz = aqz - kFlankDots[k][2];
                        const float d2 = ddx * ddx + ddy * ddy + ddz * ddz;
                        const float r2 = kFlankDots[k][3];
                        if (d2 < r2) {
                            const uint16_t dc = (kFlankDots[k][4] < 0.5f) ? kBoxNavy : kBoxChoc;
                            bc = (d2 > r2 * 0.70f) ? lerp565Fast(dc, bc, 6u) : dc;
                            break;
                        }
                    }
                } else if (qx < -0.68f) {
                    for (int k = 0; k < 2; ++k) {
                        const float ddx = qx - kRearDots[k][0];
                        const float ddy = qyP - kRearDots[k][1];
                        const float ddz = aqz - kRearDots[k][2];
                        const float d2 = ddx * ddx + ddy * ddy + ddz * ddz;
                        const float r2 = kRearDots[k][3];
                        if (d2 < r2) {
                            const uint16_t dc = (kRearDots[k][4] < 0.5f) ? kBoxNavy : kBoxChoc;
                            bc = (d2 > r2 * 0.70f) ? lerp565Fast(dc, bc, 6u) : dc;
                            break;
                        }
                    }
                }
            }

            uint32_t s = packRgb565(bc);
            const float bd = kBay[bRow | (sx & 1)];
            const float ndotl = nx * bp.Lx + ny * bp.Ly + nz * bp.Lz;
            if (ndotl > 0.12f) {
                const unsigned da = std::min(6u, static_cast<unsigned>(clampf((ndotl - 0.12f) * keyK, 0.0f, 5.8f) + bd));
                if (da > 0u) s = ((s * (16u - da) + bp.rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const unsigned saQ = std::min(8u, static_cast<unsigned>(clampf((0.12f - ndotl) * shadeK, 0.0f, 7.4f) + bd));
                if (saQ > 0u) s = ((s * (16u - saQ) + bp.shadePack * saQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (hasBounce && ny > 0.28f) {
                const unsigned ba = std::min(6u, static_cast<unsigned>((ny - 0.28f) * bounceK + bd));
                if (ba > 0u) s = ((s * (16u - ba) + bp.bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (ny < 0.25f) {
                const float ndoth = nx * bp.Hx + ny * bp.Hy + nz * bp.Hz;
                if (ndoth > 0.66f) {
                    const float sp2 = ndoth * ndoth, sp4 = sp2 * sp2, sp8 = sp4 * sp4;
                    const float cBoost = (rBox > 0.14f && ny < 0.18f) ? 1.55f : 1.15f;
                    const unsigned ga = std::min(6u, static_cast<unsigned>(clampf(sp8 * specK * cBoost, 0.0f, 6.2f) + bd));
                    if (ga > 0u) s = ((s * (16u - ga) + bp.specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (rBox > 0.68f) {
                const unsigned irA = std::min(7u, static_cast<unsigned>((rBox - 0.68f) * (7.0f / 0.06f) + 0.5f));
                if (irA > 0u) {
                    const uint32_t ip = (ny < -0.18f) ? bp.inkTopPack : bp.inkBotPack;
                    s = ((s * (16u - irA) + ip * irA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }
}

// Single-source-of-truth 2D-faithful Baby Beluga (#20) body sculpt (shared by 1x live-tank & HD showcase!):
// Plump forward-leaning melon forehead + distinct gentle smiling beak/snout step + sleek sweeping whale waist
// flowing smoothly into the tail stock; vanishes smoothly as absCy -> 0 so +90/-90 stay pure round marshmallow domes!
static inline void warpBelugaBodyCoords(float &nx, float &ny, float uxApprox, float ca, float absCy) {
    if (absCy <= 0.01f) return;
    // 1) Plump rounded balloon melon forehead cresting warmly over the front (overhangs smile softly like beluga.png!)
    const float upT = clampf((0.28f - ny) * (1.0f / 1.28f), 0.0f, 1.0f);
    const float upS = upT * upT * (3.0f - 2.0f * upT);
    const float domeShift = 0.24f * upS * absCy;
    if (ny < 0.06f && uxApprox > -0.05f) {
        const float foreT = std::min(1.0f, (uxApprox + 0.05f) * (1.0f / 0.85f));
        const float foreS = foreT * foreT * (3.0f - 2.0f * foreT);
        ny *= (1.0f - 0.095f * foreS * absCy);
    }
    // 2) Graceful monotonic teardrop cetacean waist sweeping gently into upturned tail wrist (ZERO bulbous step!)
    if (uxApprox < 0.20f) {
        const float t = std::min(1.25f, (0.20f - uxApprox) * (1.0f / 1.20f));
        const float t2 = t * t;
        const float omt = std::max(0.0f, 1.0f - t);
        ny -= (0.20f * t * omt * omt - 0.28f * t2 * t) * absCy;
        const float e = std::min(0.54f, 0.48f * t2 * absCy);
        if (ny < 0.0f) {
            const float sD = t2 * std::max(0.0f, 1.0f - 0.30f * t);
            ny *= (1.0f + 0.32f * sD * absCy);
        }
        const float yScale = 1.0f - e;
        float invY = 1.0f + e * (1.0f + e * (1.0f + e));
        invY *= (2.0f - yScale * invY);
        ny *= invY;
    }
    // 3) Forward melon shift + soft gentle beluga smile lip cushion (blunt storybook beluga, NEVER pointy dolphin beak!)
    nx -= ca * domeShift;
    if (uxApprox > 0.14f) {
        const float rxF = clampf((uxApprox - 0.14f) * (1.0f / 0.68f), 0.0f, 1.0f);
        const float rxS = rxF * rxF * (3.0f - 2.0f * rxF);
        // Very gentle melon-to-lip dimple around ny = +0.02
        const float dBridge = (ny - 0.02f) * (1.0f / 0.22f);
        const float brRaw = (fabsf(dBridge) < 1.0f) ? (1.0f - dBridge * dBridge) : 0.0f;
        // Soft broad blunt rounded beluga smiling pillow centered at ny = +0.26
        const float dLip = (ny - 0.26f) * (1.0f / 0.34f);
        const float lRaw = (fabsf(dLip) < 1.0f) ? (1.0f - dLip * dLip) : 0.0f;
        const float lPad = lRaw * (1.75f - 0.75f * lRaw);
        nx *= (1.0f + (0.042f * brRaw - 0.095f * lPad) * rxS * absCy);
    }
}

// Lean Zero-Spill 1x Live-Tank Baby Beluga (#20) C-Curved Body using 48x48 skinMip (4x less PSRAM traffic!)
static __attribute__((noinline)) void drawBelugaBody1x(uint16_t *p, const Body1xParams &bp, float cyaw, MicroZBuf &zBuf) {
    const uint16_t *const skinTex = bp.skinTex;
    const uint8_t *const rMap = bp.rMap, *const gMap = bp.gMap, *const bMap = bp.bMap;
    const unsigned fogA16 = bp.fogA16;
    const uint32_t inkTopFog = (fogA16 > 0u)
        ? (((bp.inkTopPack * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu)
        : bp.inkTopPack;
    const uint32_t inkBotFog = (fogA16 > 0u)
        ? (((bp.inkBotPack * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu)
        : bp.inkBotPack;
    const uint16_t inkTopOut = uint16_t(inkTopFog | (inkTopFog >> 16));
    const uint16_t inkBotOut = uint16_t(inkBotFog | (inkBotFog >> 16));
    static constexpr float kBay[4] = {0.125f, 0.625f, 0.875f, 0.375f};

    const int cx = bp.cx, drawY = bp.drawY;
    const int dyStart = std::max(-bp.iBoundY, 26 - drawY);
    const int dyEnd   = std::min( bp.iBoundY, H - 1 - drawY);
    const bool hasTilt = bp.hasTilt, hasSpineFlex = bp.hasSpineFlex;
    const float absCy = fabsf(cyaw);
    const float keyK = bp.keyGain * (0.62f * 5.8f);
    const float shadeK = bp.shadeGain * (0.82f * 8.4f);
    const float bounceK = bp.bounceGain * (1.42f * 6.5f);
    const bool hasBounce = (bp.bounceGain > 0.02f);
    const float zMulNx64 = bp.zMulNx * 64.0f;
    const float zMulNz64 = bp.zMulNz * 64.0f;
    const float rxApprox = fastRecip(bp.invRx);
    const float dLxDx = hasTilt ? bp.cTilt : 1.0f;
    const float dLyDx = hasTilt ? -bp.sTilt : 0.0f;
    const int zOx = zBuf.data ? zBuf.ox : 0, zOy = zBuf.data ? zBuf.oy : 0;
    const int zW = zBuf.data ? zBuf.w : 0, zH = zBuf.data ? zBuf.h : 0;
    int16_t *const zData = zBuf.data;

    for (int dy = dyStart; dy <= dyEnd; ++dy) {
        const int sy = drawY + dy;
        const float fDy = float(dy);
        int rowLimX = bp.iBoundX;
        if (!hasTilt && !hasSpineFlex) {
            const float nyEst = fDy * bp.invRy;
            const float nyLow = std::max(0.0f, fabsf(nyEst) - 0.30f * absCy) * 0.88f;
            const float nyL2 = nyLow * nyLow;
            if (nyL2 > 1.09f) continue;
            const float remX = std::max(0.0f, 1.09f - nyL2);
            const float sqrtRem = (remX >= 1.0f) ? 1.045f : gNzLut[std::min(256, int((1.0f - remX) * 256.0f))];
            const float maxNx = (sqrtRem + 0.28f * absCy) * 1.12f;
            rowLimX = std::min(bp.iBoundX, fastCeilI(maxNx * rxApprox) + 2);
        }
        const int dxStart = std::max(-rowLimX, -cx);
        const int dxEnd   = std::min( rowLimX, W - 1 - cx);
        if (dxStart > dxEnd) continue;
        uint16_t *const dstRow = p + sy * W;
        const int zLy = sy - zOy;
        int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
        const int bRow = (sy & 1) << 1;
        float lxScr = hasTilt ? (float(dxStart) * bp.cTilt + fDy * bp.sTilt) : float(dxStart);
        float lyScr = hasTilt ? (-float(dxStart) * bp.sTilt + fDy * bp.cTilt) : fDy;
        for (int dx = dxStart; dx <= dxEnd; ++dx, lxScr += dLxDx, lyScr += dLyDx) {
            float lxEval = lxScr, lyEval = lyScr, wzFlex = 0.0f, nFlexTilt = 0.0f;
            if (hasSpineFlex) {
                const float uxPre = (lxScr * bp.invRx) * bp.ca;
                if (uxPre < 0.0f) {
                    const float tF = std::min(1.0f, -uxPre);
                    const float fC = tF * tF;
                    lxEval -= bp.flexScrX * fC;
                    lyEval -= bp.flexScrY * fC;
                    wzFlex = bp.flexWz * fC;
                    nFlexTilt = bp.flexSlopeN * tF;
                }
            }
            float nx = lxEval * bp.invRx;
            if (nx * nx > 1.60f) continue;
            float ny = lyEval * bp.invRy;
            const float uxApprox = nx * bp.ca;
            warpBelugaBodyCoords(nx, ny, uxApprox, bp.ca, absCy);
            const float ny2 = ny * ny;
            if (ny2 > 1.12f) continue;
            const float rShape = nx * nx + ny2;
            if (rShape > 1.08f) continue;

            const int sx = cx + dx;
            const bool zInX = (zRow != nullptr && unsigned(sx - zOx) < unsigned(zW));
            if (rShape > 0.87f) {
                if (zInX && rShape <= 0.99f) {
                    const int16_t zSil = static_cast<int16_t>(clampf(nx * zMulNx64 + wzFlex * 64.0f, -31000.0f, 31000.0f));
                    if (zSil > zRow[sx]) zRow[sx] = zSil;
                }
                const bool topEdge = (ny < -0.18f);
                const float cov = clampf((1.08f - rShape) * (1.0f / 0.13f), 0.0f, 1.0f);
                const unsigned edgeA = static_cast<unsigned>(cov * (topEdge ? 9.5f : 11.0f) + 0.5f);
                if (edgeA > 0u) blendPixel(dstRow[sx], topEdge ? inkTopOut : inkBotOut, edgeA);
                continue;
            }
            const float nz = gNzLut[std::min(256, int(rShape * 256.0f))];
            if (zInX) {
                const int16_t zPx = static_cast<int16_t>(clampf(nx * zMulNx64 + nz * zMulNz64 + wzFlex * 64.0f, -31000.0f, 31000.0f));
                if (zPx > zRow[sx]) zRow[sx] = zPx;
            }
            const float ux = nx * bp.ca + nz * bp.sa;
            const float uxLoc = ux * bp.cFP - ny * bp.sFP;
            const float uyLoc = ux * bp.sFP + ny * bp.cFP;
            if (nFlexTilt != 0.0f) nx = clampf(nx + nFlexTilt * 0.45f, -1.0f, 1.0f);

            const int u0 = std::min(SkinMipW - 1, std::max(0, int(24.0f + 22.56f * uxLoc)));
            const int v0 = std::min(SkinMipH - 1, std::max(0, int(24.0f + 22.56f * uyLoc)));
            uint16_t col = skinTex[v0 * SkinMipW + u0];
            if (rMap) col = uint16_t((rMap[(col >> 11) & 31u] << 11) | (gMap[(col >> 5) & 63u] << 5) | bMap[col & 31u]);
            uint32_t s = packRgb565(col);

            const float bd = kBay[bRow | (sx & 1)];
            const float ndotl = nx * bp.Lx + ny * bp.Ly + nz * bp.Lz;
            if (ndotl > 0.12f) {
                const unsigned da = std::min(6u, static_cast<unsigned>(clampf((ndotl - 0.12f) * keyK, 0.0f, 5.8f) + bd));
                if (da > 0u) s = ((s * (16u - da) + bp.rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const unsigned saQ = std::min(8u, static_cast<unsigned>(clampf((0.12f - ndotl) * shadeK, 0.0f, 7.4f) + bd));
                if (saQ > 0u) s = ((s * (16u - saQ) + bp.shadePack * saQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (hasBounce && ny > 0.28f) {
                const unsigned ba = std::min(6u, static_cast<unsigned>((ny - 0.28f) * bounceK + bd));
                if (ba > 0u) s = ((s * (16u - ba) + bp.bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (rShape > 0.82f) {
                const unsigned irA = std::min(4u, static_cast<unsigned>((rShape - 0.82f) * (4.0f / 0.05f) + 0.5f));
                if (irA > 0u) {
                    const uint32_t ip = (ny < -0.18f) ? bp.inkTopPack : bp.inkBotPack;
                    s = ((s * (16u - irA) + ip * irA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + bp.fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }
}

// ===================================================================================================
// v35.1 UNIFIED 0..360-DEGREE HD-UV TRI-AXIAL 3D FISH RENDERER + PER-FISH MICRO Z-BUFFER!
// Single-pass per-pixel Z-buffering: ZERO front/back teleport pops, ZERO tail folds, ZERO eye snaps!
// ===================================================================================================
__attribute__((noinline))
static bool drawCute3DBody(uint16_t *p, unsigned id, int cx, int cy, float scale,
                           float yawRad, float pitchRad, float rollRad,
                           float phase, float puffAmt, float breathePhase,
                           float chompPulse, float cStart, float hop, bool stuffed, float reaction,
                           EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                           float eatOpen, float chewRem, bool glassPeek,
                           const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                           const FishLighting *lit,
                           int *outHatX = nullptr, int *outHatY = nullptr,
                           const Fish3DKinematics *kin = nullptr,
                           bool *outHatBehind = nullptr) {
    const int slot = skinSlot(id);
    BodySkinCache *cache = getSkinCache();
    if (!p || slot < 0 || !cache || !FrontSpecs[id].enabled) return false;
    ensureBodySkin(id);
    const auto &fs = FrontSpecs[id];

    const float swimEffort = kin ? clampf(kin->swimEffort, 0.0f, 1.0f) : 0.35f;
    const float turnWhip   = kin ? clampf(kin->turnWhip, -1.0f, 1.0f) : 0.0f;
    const float finDrag    = kin ? clampf(kin->finDrag, -1.0f, 1.0f) : 0.0f;
    const float stretchAmt = kin ? clampf(kin->stretchAmt, 0.0f, 1.0f) : 0.0f;
    const float sipRem     = kin ? std::max(0.0f, kin->sipRem) : 0.0f;
    const float napPose    = kin ? clampf(kin->napPose, 0.0f, 1.0f) : 0.0f;
    const bool sulky       = kin ? kin->sulky : false;
    const bool isBaby      = kin ? kin->isBaby : false;

    const bool inflatedPuffer = isPuffer(id) && puffAmt > 0.22f;
    const float puffGrow = 1.0f + 0.88f * puffAmt;
    const float puffBounce = puffAmt > 0.02f
        ? (1.0f + 0.048f * std::min(1.2f, puffAmt) * fastSin(phase * (puffAmt > 1.05f ? 7.5f : 3.4f))) : 1.0f;
    float chompX = 1.0f, chompY = 1.0f;
    if (chompPulse > 0.001f) {
        const float cp = clampf(chompPulse * (1.0f / 0.28f), 0.0f, 1.0f);
        const float w = fastSin((1.0f - cp) * 6.2831853f) * cp;
        chompX = 1.0f + 0.07f * w;
        chompY = 1.0f - 0.05f * w;
    }
    float cStartX = 1.0f, cStartY = 1.0f;
    if (cStart > 0.001f) {
        const float w = fastSin((cStart * (1.0f / 0.14f)) * 6.2831853f);
        cStartX = 1.0f - 0.06f * w;
        cStartY = 1.0f + 0.04f * w;
    }
    const float stretchX = 1.0f + 0.07f * stretchAmt;
    const float stretchY = 1.0f - 0.04f * stretchAmt;
    const float breathW = fastSin(breathePhase) * (isPuffer(id) ? 0.030f : 0.018f) * (1.0f + 0.45f * napPose);
    const float hopLift = hop > 0.01f ? fastSin(hop * 3.1415926f) : 0.0f;
    const int drawY = cy - int(hopLift * 13.0f);

    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const float guppyGrace = (id == 5) ? 1.08f : 1.0f;
    const float scEff = scale * puffGrow * guppyGrace;
    const float ax = std::min(30.0f, std::max(4.5f, (inflatedPuffer ? 10.8f : fs.axBase) * scEff * (stuffed ? 1.03f : 1.0f) * (2.0f - puffBounce) * chompX * cStartX * stretchX));
    const float by = std::min(29.0f, std::max(4.0f, (inflatedPuffer ? 10.8f : fs.byBase) * scEff * (stuffed ? 1.05f : 1.0f) * puffBounce * chompY * cStartY * stretchY * (1.0f + breathW)));
    const float cz = std::min(29.0f, std::max(4.0f, (inflatedPuffer ? 10.8f : fs.czBase) * scEff * (stuffed ? 1.04f : 1.0f) * (2.0f - puffBounce)));

    const float rx = sqrtf(ax * ax * cyaw * cyaw + cz * cz * syaw * syaw);
    const float ry = by;
    const float invRxSafe = 1.0f / std::max(1.0f, rx);
    const float ca = (ax * cyaw) * invRxSafe;
    const float sa = (cz * syaw) * invRxSafe;
    const float invRefR = 1.0f / std::max(6.0f, 0.5f * (ax + cz));
    // Exact world-Z formula for rotated tri-axial ellipsoid: wzPx = nx * zMulNx + nz * zMulNz!
    const float zMulNx = ((ax * ax - cz * cz) * cyaw * syaw) * invRxSafe;
    const float zMulNz = (ax * cz) * invRxSafe;

    // Initialize tight Per-Fish Micro Z-Buffer (zero-wait Internal SRAM when registered, else PSRAM fallback!)
    // Tilt/roll-aware half-extents cover full tail + dorsal/anal sails + inflated spines even at 1.45x zoom & 90 deg LoopRoll!
    const float screenTilt = rollRad - pitchRad * cyaw;
    const bool hasTilt = (fabsf(screenTilt) > 0.015f);
    const float cTilt = hasTilt ? fastCos(screenTilt) : 1.0f;
    const float sTilt = hasTilt ? fastSin(screenTilt) : 0.0f;
    uint32_t (*subNowUs)() = (gDrawProf && gDrawProf->nowUs && gDrawProf->subFishSp == 255) ? gDrawProf->nowUs : nullptr;
    uint32_t subT0 = subNowUs ? subNowUs() : 0u;
    MicroZBuf zBuf{};
    {
        const float zPadPuff = inflatedPuffer ? 10.0f : 0.0f;
        const float zReachX = rx + fs.tailLenPx * scEff * 0.92f + zPadPuff;
        const float zReachY = ry + 18.0f * scEff + zPadPuff;
        zBuf.init(activeZBufPtr(cache), cx, drawY,
                  fastCeilI(zReachX * fabsf(cTilt) + zReachY * fabsf(sTilt)) + 6,
                  fastCeilI(zReachX * fabsf(sTilt) + zReachY * fabsf(cTilt)) + 6);
    }
    if (subNowUs) {
        const uint32_t t = subNowUs();
        gDrawProf->subFishSp = uint8_t(id);
        gDrawProf->subZInitUs = t - subT0;
        subT0 = t;
    }

    // Organic 3D swimming & turning spine C-curve flex for streamlined swimmers (0 flex on rigid Boxfish/Puffers/Discs!)
    const bool hasSpineFlex = !inflatedPuffer && (id == 1 || id == 2 || id == 4 || id == 5 || id == 7 || id == 19 || id == 20);
    const float flexGain = !hasSpineFlex ? 0.0f
        : (id == 5 || id == 7) ? 0.34f
        : (id == 2 || id == 19) ? 0.30f
        : (id == 20) ? 0.24f
        : 0.22f;
    const float flexEff = (0.65f + 0.55f * swimEffort) * (1.0f - 0.72f * napPose);
    const BelugaSwimKinematics belKin = (id == 20 && !inflatedPuffer)
        ? computeBelugaSwimKinematics(phase, (swimEffort > 0.75f ? 0.5f : 0.0f), napPose)
        : BelugaSwimKinematics{};
    // Baby Beluga (#20) is a cetacean: ZERO fish left-right tail wiggle during cruise (only gentle turnWhip curve!),
    // paired with pure phase-locked dorsoventral spineFlexY!
    const float spineFlexZ = !hasSpineFlex ? 0.0f
        : (id == 20) ? (turnWhip * 2.8f * flexGain * scEff)
        : ((turnWhip * 4.8f + fastSin(phase * ((id == 5) ? 1.75f : 1.55f) + 0.65f) * 2.1f * flexEff) * flexGain * scEff);
    const float spineFlexY = (id == 20 && !inflatedPuffer)
        ? (belKin.spineY * 1.90f * scEff * fabsf(cyaw))
        : 0.0f;

    const auto rotBodyPx = [&](float lx, float ly, float lz, float &wxPx, float &wyPx, float &wzPx) {
        const float bx = lx * ax, by0 = ly * by, bz = lz * cz;
        const float px = bx * cpitch + by0 * spitch;
        const float py = -bx * spitch + by0 * cpitch;
        const float yx = px * cyaw - bz * syaw;
        const float yz = px * syaw + bz * cyaw;
        wxPx = yx * croll - py * sroll;
        wyPx = yx * sroll + py * croll;
        wzPx = yz;
    };
    const auto rotVecPx = [&](float ox, float oy, float oz, float &wxPx, float &wyPx, float &wzPx) {
        const float px = ox * cpitch + oy * spitch;
        const float py = -ox * spitch + oy * cpitch;
        const float yx = px * cyaw - oz * syaw;
        const float yz = px * syaw + oz * cyaw;
        wxPx = yx * croll - py * sroll;
        wyPx = yx * sroll + py * croll;
        wzPx = yz;
    };

    // Unified species-matched pastel storybook crayon inks (replaces harsh dark marker rings across ALL 22 species!)
    const uint16_t rawSpeciesInk = (id == 0)  ? f3Rgb(124, 66, 38)
                                 : (id == 2)  ? f3Rgb(92, 62, 134)
                                 : (id == 3)  ? f3Rgb(118, 56, 42)
                                 : (id == 4)  ? f3Rgb(108, 72, 108)
                                 : (id == 5)  ? f3Rgb(54, 90, 122)
                                 : (id == 6)  ? f3Rgb(46, 98, 66)
                                 : (id == 8)  ? f3Rgb(60, 82, 114)
                                 : (id == 9)  ? f3Rgb(44, 96, 118)
                                 : (id == 11) ? f3Rgb(120, 54, 48)
                                 : (id == 12) ? f3Rgb(120, 76, 38)
                                 : (id == 13) ? f3Rgb(124, 58, 76)
                                 : (id == 18) ? f3Rgb(116, 70, 36)
                                 : (id == 19) ? f3Rgb(118, 76, 64)
                                 : (id == 20) ? f3Rgb(76, 112, 152)
                                 : f3Rgb(44, 54, 86);
    Shade3DCtx scBody = makeShade3DCtx(lit, rMap, gMap, bMap, rawSpeciesInk, 1.0f);
    if (id == 0 || id == 3) {
        const uint16_t warmTopInk = applyTint(id == 0 ? f3Rgb(152, 86, 48) : f3Rgb(144, 72, 52), rMap, gMap, bMap);
        scBody.inkTopPack = packRgb565((scBody.fogA16 > 0u) ? lerp565Fast(warmTopInk, scBody.fogCol, std::min(5u, scBody.fogA16)) : warmTopInk);
    } else if (id == 6 || id == 9) {
        const uint16_t coolTopInk = applyTint(id == 6 ? f3Rgb(62, 122, 82) : f3Rgb(62, 122, 142), rMap, gMap, bMap);
        scBody.inkTopPack = packRgb565((scBody.fogA16 > 0u) ? lerp565Fast(coolTopInk, scBody.fogCol, std::min(5u, scBody.fogA16)) : coolTopInk);
    } else if (id == 20) {
        const uint16_t belTopInk = applyTint(f3Rgb(104, 146, 184), rMap, gMap, bMap);
        scBody.inkTopPack = packRgb565((scBody.fogA16 > 0u) ? lerp565Fast(belTopInk, scBody.fogCol, std::min(5u, scBody.fogA16)) : belTopInk);
    } else if (id == 18) {
        const uint16_t boxTopInk = applyTint(f3Rgb(148, 92, 44), rMap, gMap, bMap);
        scBody.inkTopPack = packRgb565((scBody.fogA16 > 0u) ? lerp565Fast(boxTopInk, scBody.fogCol, std::min(5u, scBody.fogA16)) : boxTopInk);
    }
    if (id == 2) {
        const uint16_t betTopInk = applyTint(f3Rgb(112, 82, 152), rMap, gMap, bMap);
        scBody.inkTopPack = packRgb565((scBody.fogA16 > 0u) ? lerp565Fast(betTopInk, scBody.fogCol, std::min(5u, scBody.fogA16)) : betTopInk);
        const uint16_t rawSh = scBody.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        scBody.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(118, 76, 156), rMap, gMap, bMap), 8u));
    } else if (id == 0 || id == 3 || id == 12 || id == 18) {
        const uint16_t rawSh = scBody.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        scBody.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(148, 72, 40), rMap, gMap, bMap), 8u));
    } else if (id == 4 || id == 11 || id == 13) {
        const uint16_t rawSh = scBody.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        scBody.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(128, 56, 86), rMap, gMap, bMap), 7u));
    } else if (id == 6) {
        const uint16_t rawSh = scBody.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        scBody.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(44, 116, 68), rMap, gMap, bMap), 7u));
    } else if (id == 19) {
        // Warm porcelain-ivory shadow bias so Tancho Koi's white belly stays luminous cream instead of cool grey!
        const uint16_t rawSh = scBody.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        scBody.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(142, 112, 92), rMap, gMap, bMap), 6u));
    } else if (id == 20) {
        // Dreamy storybook icy baby-sky-blue shadow tint matching beluga.png (creamy snow-white + pastel sky-blue belly, ZERO grey stone!)
        const uint16_t rawSh = scBody.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        scBody.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(158, 210, 244), rMap, gMap, bMap), 11u));
    }
    const unsigned fogA16 = scBody.fogA16;
    const uint16_t fogCol = scBody.fogCol;
    const uint16_t finColA = applyTint(fs.finColA, rMap, gMap, bMap);
    const uint16_t finColB = applyTint(fs.finColB, rMap, gMap, bMap);
    const uint16_t inkCol = applyTint(f3Rgb(39, 47, 78), rMap, gMap, bMap);

    // ===============================================================================================
    // Pass 2: Opaque Tri-Axial 3D Body (and True 3D Rotated Rounded-Cube SDF for Yellow Boxfish #18!)
    // ZERO callx8 libm calls in inner pixel loop + 4A Storybook Velvet Shading + 3D Water Caustics!
    // (Note: Puffer spines & Coral resting nubs now render in ONE Z-buffered pass after Pass 2 -> ZERO pop!)
    // ===============================================================================================
    const float Lx = scBody.Lx, Ly = scBody.Ly, Lz = scBody.Lz;
    const float Hx = scBody.Hx, Hy = scBody.Hy, Hz = scBody.Hz;
    const float bounceGain = scBody.bounceGain;
    const float causticGain = scBody.causticGain;
    const int causticPhaseI = scBody.causticPhaseI;
    const uint32_t rimPack = scBody.rimPack, specPack = scBody.specPack, causticPack = scBody.causticPack;
    const uint32_t shadePack = scBody.shadePack, bouncePack = scBody.bouncePack;
    const uint32_t fogPack = scBody.fogPack, inkBotPack = scBody.inkBotPack, inkTopPack = scBody.inkTopPack;
    const float keyGain = scBody.keyGain, shadeGain = scBody.shadeGain, specGain = scBody.specGain;

    const uint16_t *const skinTex = cache->skin[slot];
    const float frontPitch = pitchRad * syaw * syaw;
    const float cFP = (fabsf(frontPitch) > 0.015f) ? fastCos(frontPitch) : 1.0f;
    const float sFP = (fabsf(frontPitch) > 0.015f) ? fastSin(frontPitch) : 0.0f;

    const bool isBoxy = (fs.boxyExp > 0.5f);
    const float boxAbsCy = fabsf(cyaw), boxAbsSy = fabsf(syaw);
    const float boxHalfW = ax * boxAbsCy + cz * boxAbsSy;
    const float boxInvAx = 1.0f / std::max(1.0f, ax);
    const float boxInvCz = 1.0f / std::max(1.0f, cz);
    const float boxInvSy = (boxAbsSy > 1e-3f) ? (1.0f / syaw) : 0.0f;
    const float boxInvCy = (boxAbsCy > 1e-3f) ? (1.0f / cyaw) : 0.0f;
    const float boxBevelR = std::max(2.6f, 0.44f * std::min(ax, cz));
    const float boxInvBevelR = 1.0f / boxBevelR;
    const float boxInvHalfW = 1.0f / std::max(1.0f, boxHalfW);

    const float flexScrX = hasSpineFlex ? (-spineFlexZ * syaw) : 0.0f;
    const float flexScrY = hasSpineFlex ? spineFlexY : 0.0f;
    const float flexWz   = hasSpineFlex ? (spineFlexZ * cyaw) : 0.0f;
    const float flexSlopeN = hasSpineFlex ? clampf(spineFlexZ * (1.20f / std::max(6.0f, ax)), -0.35f, 0.35f) : 0.0f;
    // #7 Neon Tetra: ignites electric-cyan + ruby shimmer BOTH in moonlit night AND during daytime NeonFlash reaction!
    const float neonNightAmt = (id == 7 && scBody.litOn && lit->nightAmt > 0.45f)
        ? clampf((lit->nightAmt - 0.45f) * (1.0f / 0.55f), 0.0f, 1.0f) * (0.78f + 0.22f * fastSin(phase * 2.4f))
        : 0.0f;
    const float neonFlashAmt = (id == 7 && reaction > 0.08f)
        ? clampf(reaction * 1.15f, 0.0f, 1.0f) * (0.76f + 0.24f * fastSin(phase * 5.2f))
        : 0.0f;
    const float neonNightGlow = std::max(neonNightAmt, neonFlashAmt);
    const uint32_t neonGlowPack = packRgb565(f3Rgb(144, 255, 255));
    const uint32_t neonRedPack  = packRgb565(f3Rgb(255, 92, 114));

    const float boundRx = isBoxy ? (boxHalfW + 1.0f) : (rx + fabsf(flexScrX) + (id == 20 ? rx * 0.30f : 0.0f));
    const float boundRy = ry + fabsf(flexScrY) + (id == 20 ? ry * 0.26f : 0.0f);
    const int iBoundX = hasTilt ? (fastCeilI(boundRx * fabsf(cTilt) + boundRy * fabsf(sTilt)) + 2) : (fastCeilI(boundRx) + 1);
    const int iBoundY = hasTilt ? (fastCeilI(boundRx * fabsf(sTilt) + boundRy * fabsf(cTilt)) + 2) : (fastCeilI(boundRy) + 1);
    const float invRx = 1.0f / std::max(1.0f, rx);
    const float invRy = 1.0f / std::max(1.0f, ry);
    const float rearTaper = inflatedPuffer ? 0.0f : fs.rearTaper;
    static constexpr float bayer2[4] = {0.125f, 0.625f, 0.875f, 0.375f};

    const bool hdMode = (lit != nullptr && lit->hdShowcase);
    if (!hdMode && !isBoxy && id != 20) {
        Body1xParams bp{};
        bp.skinTex = cache->skinMip[slot]; bp.rMap = rMap; bp.gMap = gMap; bp.bMap = bMap;
        bp.cx = cx; bp.drawY = drawY; bp.iBoundX = iBoundX; bp.iBoundY = iBoundY;
        bp.id = id; bp.fogA16 = fogA16; bp.causticPhaseI = causticPhaseI;
        bp.hasTilt = hasTilt; bp.hasSpineFlex = hasSpineFlex;
        bp.cTilt = cTilt; bp.sTilt = sTilt; bp.invRx = invRx; bp.invRy = invRy;
        bp.ca = ca; bp.sa = sa; bp.cFP = cFP; bp.sFP = sFP;
        bp.zMulNx = zMulNx; bp.zMulNz = zMulNz;
        bp.flexScrX = flexScrX; bp.flexScrY = flexScrY; bp.flexWz = flexWz; bp.flexSlopeN = flexSlopeN;
        bp.rearTaper = rearTaper;
        bp.Lx = Lx; bp.Ly = Ly; bp.Lz = Lz; bp.Hx = Hx; bp.Hy = Hy; bp.Hz = Hz;
        bp.keyGain = keyGain; bp.shadeGain = shadeGain; bp.specGain = isBaby ? 0.0f : specGain;
        bp.bounceGain = bounceGain; bp.causticGain = isBaby ? 0.0f : causticGain; bp.neonNightGlow = neonNightGlow;
        bp.rimPack = rimPack; bp.specPack = specPack; bp.causticPack = causticPack;
        bp.shadePack = shadePack; bp.bouncePack = bouncePack; bp.fogPack = fogPack;
        bp.inkBotPack = inkBotPack; bp.inkTopPack = inkTopPack;
        bp.neonGlowPack = neonGlowPack; bp.neonRedPack = neonRedPack;
        drawBodyEllipsoid1x(p, bp, zBuf);
    } else if (!hdMode && isBoxy) {
        Boxy1xParams bp{};
        bp.rMap = rMap; bp.gMap = gMap; bp.bMap = bMap;
        bp.cx = cx; bp.drawY = drawY; bp.iBoundX = iBoundX; bp.iBoundY = iBoundY;
        bp.fogA16 = fogA16; bp.hasTilt = hasTilt;
        bp.cTilt = cTilt; bp.sTilt = sTilt; bp.invRy = invRy;
        bp.ax = ax; bp.cz = cz; bp.cyaw = cyaw; bp.syaw = syaw; bp.cFP = cFP; bp.sFP = sFP;
        bp.boxAbsCy = boxAbsCy; bp.boxAbsSy = boxAbsSy; bp.boxHalfW = boxHalfW;
        bp.boxInvAx = boxInvAx; bp.boxInvCz = boxInvCz; bp.boxInvSy = boxInvSy; bp.boxInvCy = boxInvCy;
        bp.boxBevelR = boxBevelR; bp.boxInvBevelR = boxInvBevelR; bp.boxInvHalfW = boxInvHalfW;
        bp.Lx = Lx; bp.Ly = Ly; bp.Lz = Lz; bp.Hx = Hx; bp.Hy = Hy; bp.Hz = Hz;
        bp.keyGain = keyGain; bp.shadeGain = shadeGain; bp.specGain = specGain; bp.bounceGain = bounceGain;
        bp.rimPack = rimPack; bp.specPack = specPack; bp.shadePack = shadePack;
        bp.bouncePack = bouncePack; bp.fogPack = fogPack; bp.inkBotPack = inkBotPack; bp.inkTopPack = inkTopPack;
        drawBoxyBody1x(p, bp, zBuf);
    } else if (!hdMode && id == 20) {
        Body1xParams bp{};
        bp.skinTex = cache->skinMip[slot]; bp.rMap = rMap; bp.gMap = gMap; bp.bMap = bMap;
        bp.cx = cx; bp.drawY = drawY; bp.iBoundX = iBoundX; bp.iBoundY = iBoundY;
        bp.id = id; bp.fogA16 = fogA16; bp.causticPhaseI = causticPhaseI;
        bp.hasTilt = hasTilt; bp.hasSpineFlex = hasSpineFlex;
        bp.cTilt = cTilt; bp.sTilt = sTilt; bp.invRx = invRx; bp.invRy = invRy;
        bp.ca = ca; bp.sa = sa; bp.cFP = cFP; bp.sFP = sFP;
        bp.zMulNx = zMulNx; bp.zMulNz = zMulNz;
        bp.flexScrX = flexScrX; bp.flexScrY = flexScrY; bp.flexWz = flexWz; bp.flexSlopeN = flexSlopeN;
        bp.rearTaper = 0.0f;
        bp.Lx = Lx; bp.Ly = Ly; bp.Lz = Lz; bp.Hx = Hx; bp.Hy = Hy; bp.Hz = Hz;
        bp.keyGain = keyGain; bp.shadeGain = shadeGain; bp.specGain = specGain;
        bp.bounceGain = bounceGain; bp.causticGain = 0.0f; bp.neonNightGlow = 0.0f;
        bp.rimPack = rimPack; bp.specPack = specPack; bp.causticPack = causticPack;
        bp.shadePack = shadePack; bp.bouncePack = bouncePack; bp.fogPack = fogPack;
        bp.inkBotPack = inkBotPack; bp.inkTopPack = inkTopPack;
        drawBelugaBody1x(p, bp, cyaw, zBuf);
    } else [&]() __attribute__((noinline)) {
        for (int dy = -iBoundY; dy <= iBoundY; ++dy) {
        const int sy = drawY + dy;
        if (sy < 26 || sy >= H) continue;
        uint16_t *dstRow = p + sy * W;
        const int bRow = (sy & 1) << 1;
        const float fDy = float(dy);
        for (int dx = -iBoundX; dx <= iBoundX; ++dx) {
            const int sx = cx + dx;
            if (unsigned(sx) >= unsigned(W)) continue;
            const float fDx = float(dx);
            const float lxScr = hasTilt ? (fDx * cTilt + fDy * sTilt) : fDx;
            const float lyScr = hasTilt ? (-fDx * sTilt + fDy * cTilt) : fDy;

            float nx = 0.0f, ny = 0.0f, nz = 1.0f;
            float uxLoc = 0.0f, uyLoc = 0.0f;
            float boxCornerBoost = 1.0f;
            uint16_t boxDirectCol = 0;

            float innerRimT = 0.0f;
            if (isBoxy) {
                // Soft Puffed 3D Pillow-Cube SDF + Seamless True-3D Local-Coord Polka Dots (clean spot-free eye cheek!)
                // Gently pillowed convex walls replace sharp cardboard brick look while keeping 0 sqrtf/div per pixel!
                const float absLx = fabsf(lxScr);
                if (absLx > boxHalfW * 1.08f + 1.0f) continue;
                const float qy = lyScr * invRy;
                const float absQy = fabsf(qy);
                if (absQy > 1.12f) continue;
                const float qyC = std::min(1.0f, absQy);
                const float qxC = std::min(1.0f, absLx * boxInvHalfW);
                // Soft convex pillow bulge on horizontal & vertical cushion walls!
                const float puffH = boxHalfW * (1.0f + 0.068f * (1.0f - qyC * qyC));
                const float puffV = 1.0f + 0.065f * (1.0f - qxC * qxC);
                const float eH = clampf((absLx - (puffH - boxBevelR)) * boxInvBevelR, 0.0f, 1.15f);
                const float eV = clampf((absQy - (puffV - 0.48f)) * (1.0f / 0.48f), 0.0f, 1.15f);
                const float rBox = eH * eH + eV * eV;
                if (rBox > 1.08f) continue;

                float tx0 = -1e4f, tx1 = 1e4f;
                if (boxAbsSy > 1e-3f) {
                    tx0 = (-ax - lxScr * cyaw) * boxInvSy;
                    tx1 = ( ax - lxScr * cyaw) * boxInvSy;
                    if (tx0 > tx1) std::swap(tx0, tx1);
                }
                float tz0 = -1e4f, tz1 = 1e4f;
                if (boxAbsCy > 1e-3f) {
                    tz0 = (-cz + lxScr * syaw) * boxInvCy;
                    tz1 = ( cz + lxScr * syaw) * boxInvCy;
                    if (tz0 > tz1) std::swap(tz0, tz1);
                }
                const float tNear = std::max(tx0, tz0);
                const float tFar  = std::min(tx1, tz1);
                const float wzHit = (tFar >= tNear) ? tFar : (0.5f * (tNear + tFar));

                if (rBox > 0.74f) {
                    if (rBox <= 0.98f) {
                        const int16_t zSil = static_cast<int16_t>(clampf((wzHit - boxBevelR * 0.30f) * 64.0f, -31000.0f, 31000.0f));
                        zBuf.write(sx, sy, zSil);
                    }
                    const bool topEdge = (qy < -0.25f);
                    uint32_t ip = topEdge ? inkTopPack : inkBotPack;
                    if (fogA16 > 0u) ip = ((ip * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    const float cov = clampf((1.08f - rBox) * (1.0f / 0.19f), 0.0f, 1.0f);
                    const unsigned edgeA = static_cast<unsigned>(cov * (topEdge ? 10.5f : 12.5f) + 0.5f);
                    if (edgeA > 0u) blendPixel(dstRow[sx], uint16_t(ip | (ip >> 16)), edgeA);
                    continue;
                }

                const float wzPx = wzHit * cFP + lyScr * (sFP * syaw) - boxBevelR * 0.24f * rBox;
                zBuf.write(sx, sy, static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f)));

                const float qxRaw = clampf((lxScr * cyaw + wzHit * syaw) * boxInvAx, -1.0f, 1.0f);
                const float qz = clampf((-lxScr * syaw + wzHit * cyaw) * boxInvCz, -1.0f, 1.0f);
                const float qx = clampf(qxRaw * cFP - qy * sFP, -1.0f, 1.0f);
                const float qyP = clampf(qxRaw * sFP + qy * cFP, -1.0f, 1.0f);
                // Softer pillow-bevel normal core (0.48 vs 0.62) for plump ceramic figurine shine!
                constexpr float kCore = 0.48f;
                const float lnx = (qx > kCore) ? (qx - kCore) : ((qx < -kCore) ? (qx + kCore) : (qx * 0.20f));
                const float lny = (qyP > kCore) ? (qyP - kCore) : ((qyP < -kCore) ? (qyP + kCore) : (qyP * 0.20f));
                const float lnz = (qz > kCore) ? (qz - kCore) : ((qz < -kCore) ? (qz + kCore) : (qz * 0.20f));
                const float nL2 = lnx * lnx + lny * lny + lnz * lnz;
                const float invNL = (nL2 > 1e-6f) ? invSqrtFast(nL2) : 1.0f;
                const float unx0 = lnx * invNL, uny0 = lny * invNL, unz = lnz * invNL;
                const float unx = unx0 * cFP + uny0 * sFP;
                const float uny = -unx0 * sFP + uny0 * cFP;
                nx = unx * cyaw - unz * syaw;
                ny = uny;
                nz = std::max(0.08f, unx * syaw + unz * cyaw);

                // Plush marigold pillow-cube base + crisp 3D polka dots with CLEAN SPOT-FREE YELLOW CHEEK HALO around big eye!
                const float aqz = fabsf(qz);
                constexpr uint16_t kBoxTop  = f3Rgb(255, 246, 152);
                constexpr uint16_t kBoxMid  = f3Rgb(255, 214, 52);
                constexpr uint16_t kBoxCrm  = f3Rgb(255, 238, 188);
                constexpr uint16_t kBoxNavy = f3Rgb(34, 66, 112);
                constexpr uint16_t kBoxChoc = f3Rgb(138, 78, 42);
                uint16_t bc = kBoxMid;
                if (qyP < -0.56f) {
                    bc = lerp565Fast(kBoxTop, kBoxMid, static_cast<unsigned>(clampf((qyP + 0.88f) * 26.0f, 0.0f, 10.0f)));
                } else if (qyP > 0.66f && qx > -0.68f && qx < 0.72f) {
                    bc = lerp565Fast(kBoxMid, kBoxCrm, static_cast<unsigned>(clampf((qyP - 0.66f) * 52.0f, 0.0f, 16.0f)));
                }
                // Carefully placed 3D polka dots kept completely clear of front face (qx>0.64) AND big eye cheek halo!
                static constexpr float kBoxDots3D[9][5] = {
                    {-0.60f, -0.44f, 0.94f, 0.052f, 0.0f}, // Rear-upper flank navy
                    {-0.16f, -0.50f, 0.94f, 0.044f, 1.0f}, // Mid-upper flank choc
                    { 0.16f, -0.62f, 0.92f, 0.032f, 1.0f}, // High-crown choc (well above big eye!)
                    {-0.48f,  0.14f, 0.94f, 0.048f, 1.0f}, // Rear-mid flank choc
                    {-0.06f,  0.04f, 0.94f, 0.050f, 0.0f}, // Center-mid flank navy (well behind eye!)
                    {-0.58f,  0.54f, 0.94f, 0.042f, 0.0f}, // Rear-lower flank navy
                    { 0.30f,  0.56f, 0.94f, 0.038f, 0.0f}, // Front-lower flank navy (well below eye!)
                    {-0.94f, -0.34f, 0.44f, 0.044f, 0.0f}, // Rear face upper navy
                    {-0.94f,  0.34f, 0.44f, 0.042f, 1.0f}, // Rear face lower choc
                };
                const bool inEyeHalo = (qx > 0.22f && qyP > -0.44f && qyP < 0.28f);
                if (qx < 0.62f && !inEyeHalo) {
                    for (int k = 0; k < 9; ++k) {
                        const float ddx = qx - kBoxDots3D[k][0];
                        const float ddy = qyP - kBoxDots3D[k][1];
                        const float ddz = aqz - kBoxDots3D[k][2];
                        const float d2 = ddx * ddx + ddy * ddy + ddz * ddz;
                        const float r2 = kBoxDots3D[k][3];
                        if (d2 < r2) {
                            const uint16_t dc = (kBoxDots3D[k][4] < 0.5f) ? kBoxNavy : kBoxChoc;
                            bc = (d2 > r2 * 0.70f) ? lerp565Fast(dc, bc, 6u) : dc;
                            break;
                        }
                    }
                }
                boxCornerBoost = (rBox > 0.14f && ny < 0.18f) ? 1.55f : 1.15f;
                boxDirectCol = bc;
                if (rBox > 0.68f) innerRimT = (rBox - 0.68f) * (1.0f / 0.06f);
            } else {
                float lxEval = lxScr, lyEval = lyScr;
                float wzFlex = 0.0f;
                float nFlexTilt = 0.0f;
                if (hasSpineFlex) {
                    const float uxPre = (lxScr * invRx) * ca;
                    if (uxPre < 0.0f) {
                        const float tF = std::min(1.0f, -uxPre);
                        const float fC = tF * tF;
                        lxEval -= flexScrX * fC;
                        lyEval -= flexScrY * fC;
                        wzFlex = flexWz * fC;
                        nFlexTilt = flexSlopeN * tF;
                    }
                }
                nx = lxEval * invRx;
                const float nx2 = nx * nx;
                if (nx2 > (id == 20 ? 1.60f : 1.12f)) continue;

                ny = lyEval * invRy;
                const float uxApprox = nx * ca;
                if (id == 20) {
                    warpBelugaBodyCoords(nx, ny, uxApprox, ca, fabsf(cyaw));
                } else {
                    if ((id == 8 && uxApprox > 0.04f) || (id == 4 && uxApprox > 0.16f)) {
                        // Angelfish (#8) regal diamond beak & Pearl Gourami (#4) sleek horizontal rose-leaf nose taper (ZERO divisions!)
                        const float uStart = (id == 8) ? 0.04f : 0.16f;
                        const float st = std::min(1.0f, (uxApprox - uStart) * ((id == 8) ? (1.0f / 0.96f) : (1.0f / 0.84f)));
                        const float eS = std::min(0.38f, ((id == 8) ? 0.35f : 0.24f) * st * st);
                        const float yScaleS = 1.0f - eS;
                        float invYS = 1.0f + eS * (1.0f + eS);
                        invYS *= (2.0f - yScaleS * invYS);
                        ny *= invYS;
                    } else if (rearTaper > 0.01f && uxApprox < -0.10f) {
                        const float rt = (-uxApprox - 0.10f) * (1.0f / 0.90f);
                        const float e = std::min(0.45f, rearTaper * rt * rt);
                        const float yScale = 1.0f - e;
                        float invY = 1.0f + e * (1.0f + e);
                        invY *= (2.0f - yScale * invY);
                        ny *= invY;
                    }
                }
                const float ny2 = ny * ny;
                if (ny2 > 1.12f) continue;

                const float rShape = nx * nx + ny2;
                if (rShape > 1.08f) continue;

                if (rShape > 0.87f) {
                    if (rShape <= 0.99f) {
                        const int16_t zSil = static_cast<int16_t>(clampf((nx * zMulNx + wzFlex) * 64.0f, -31000.0f, 31000.0f));
                        zBuf.write(sx, sy, zSil);
                    }
                    const bool topEdge = (ny < -0.18f);
                    uint32_t ip = topEdge ? inkTopPack : inkBotPack;
                    if (fogA16 > 0u) ip = ((ip * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    const float cov = clampf((1.08f - rShape) * (1.0f / 0.13f), 0.0f, 1.0f);
                    const bool softPastelHD = (id == 5 || id == 8 || id == 11 || id == 19);
                    const float rimTopA = (id == 2 || id == 20) ? 9.5f : (softPastelHD ? 10.2f : 12.5f);
                    const float rimBotA = (id == 20) ? 11.0f : (id == 2 ? 11.5f : (softPastelHD ? 12.2f : 14.2f));
                    const unsigned edgeA = static_cast<unsigned>(cov * (topEdge ? rimTopA : rimBotA) + 0.5f);
                    if (edgeA > 0u) blendPixel(dstRow[sx], uint16_t(ip | (ip >> 16)), edgeA);
                    continue;
                }
                if (rShape > 0.82f) innerRimT = (rShape - 0.82f) * (1.0f / 0.05f);

                nz = gNzLut[std::min(256, int(rShape * 256.0f))];
                const float wzPx = nx * zMulNx + nz * zMulNz + wzFlex;
                zBuf.write(sx, sy, static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f)));

                const float ux = nx * ca + nz * sa;
                uxLoc = ux * cFP - ny * sFP;
                uyLoc = ux * sFP + ny * cFP;
                if (nFlexTilt != 0.0f) {
                    nx = clampf(nx + nFlexTilt * 0.45f, -1.0f, 1.0f);
                }
            }

            uint16_t col = boxDirectCol;
            if (!isBoxy) {
                const float uF = clampf(0.50f + 0.48f * uxLoc, 0.0f, 1.0f) * float(SkinW - 1);
                const float vF = clampf(0.50f + 0.48f * uyLoc, 0.0f, 1.0f) * float(SkinH - 1);
                if (hdMode) {
                    // Fish Guide zoomed showcase: full 2x2 SWAR bilinear UV filter on 96x96 HD skin!
                    const int u0 = int(uF), u1 = (u0 < SkinW - 1) ? (u0 + 1) : u0;
                    const int v0 = int(vF), v1 = (v0 < SkinH - 1) ? (v0 + 1) : v0;
                    const unsigned fu = static_cast<unsigned>((uF - float(u0)) * 16.0f);
                    const unsigned fv = static_cast<unsigned>((vF - float(v0)) * 16.0f);
                    const uint16_t *row0 = skinTex + v0 * SkinW;
                    const uint16_t *row1 = skinTex + v1 * SkinW;
                    col = bilerp565(row0[u0], row0[u1], row1[u0], row1[u1], fu, fv);
                } else {
                    // Live 1x tank: 96x96 skin is already ~4x supersampled -> 1-tap rounded read cuts OPI PSRAM traffic 4x!
                    const int u0 = std::min(SkinW - 1, int(uF + 0.5f));
                    const int v0 = std::min(SkinH - 1, int(vF + 0.5f));
                    col = skinTex[v0 * SkinW + u0];
                }
            }
            if (rMap) {
                col = uint16_t((rMap[(col >> 11) & 31u] << 11) |
                               (gMap[(col >> 5) & 63u] << 5) |
                               bMap[col & 31u]);
            }
            uint32_t s = packRgb565(col);

            // Subtle storybook paper-tooth grain modulating 2x2 Bayer dither (zero int->float conversion!)
            static constexpr float kToothBody[8] = {-0.075f, -0.050f, -0.025f, 0.0f, 0.025f, 0.050f, 0.075f, 0.100f};
            const unsigned tooth = ((unsigned(sx) * 73u ^ unsigned(sy) * 139u) & 7u);
            const float bd = bayer2[bRow | (sx & 1)] + kToothBody[tooth];
            const float ndotl = nx * Lx + ny * Ly + nz * Lz;
            const float fres = (ny < 0.22f) ? ((1.0f - nz) * (1.0f - nz) * clampf(0.46f - ny * 0.68f, 0.0f, 0.92f) * 0.70f) : 0.0f;
            if (ndotl > 0.12f) {
                const float fDa = clampf((ndotl - 0.12f) * keyGain * 0.62f + fres * 0.74f, 0.0f, 1.0f) * 5.8f;
                const unsigned da = std::min(6u, static_cast<unsigned>(fDa + bd));
                if (da > 0u) s = ((s * (16u - da) + rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const float fSa = clampf((0.12f - ndotl) * shadeGain * 0.82f, 0.0f, 0.88f) * 8.4f;
                const unsigned saQ = std::min(8u, static_cast<unsigned>(fSa + bd));
                if (saQ > 0u) s = ((s * (16u - saQ) + shadePack * saQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                if (fres > 0.12f && ny < 0.05f) {
                    const unsigned fa = std::min(5u, static_cast<unsigned>(fres * 5.4f + bd));
                    if (fa > 0u) s = ((s * (16u - fa) + rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            // Normal-gated animated 3D water caustics dancing across upward-facing fish backs (64-byte LUT, 0 trig!)
            if (ny < -0.18f && causticGain > 0.05f) {
                const unsigned c1 = unsigned((sx * 3 + sy * 2 + causticPhaseI) >> 1) & 63u;
                const unsigned c2 = unsigned((sx * 2 - sy * 3 - (causticPhaseI >> 1)) >> 1) & 63u;
                const unsigned cw = (unsigned(kCausticLut[c1]) * unsigned(kCausticLut[c2])) >> 4;
                if (cw > 2u) {
                    const unsigned caQ = std::min(5u, static_cast<unsigned>(float(cw) * (-ny - 0.18f) * causticGain * 0.56f + bd));
                    if (caQ > 0u) s = ((s * (16u - caQ) + causticPack * caQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (bounceGain > 0.02f && ny > 0.28f) {
                const unsigned ba = std::min(6u, static_cast<unsigned>((ny - 0.28f) * 1.42f * bounceGain * 6.5f + bd));
                if (ba > 0u) s = ((s * (16u - ba) + bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            // 4A Storybook Velvet specular (plus glossy varnished corner sheen on #18 Yellow Boxfish!)
            if (ny < 0.25f) {
                const float ndoth = nx * Hx + ny * Hy + nz * Hz;
                const float spThresh = isBoxy ? 0.66f : 0.74f;
                if (ndoth > spThresh) {
                    const float sp2 = ndoth * ndoth, sp4 = sp2 * sp2, sp8 = sp4 * sp4;
                    const unsigned maxGa = isBoxy ? 6u : 4u;
                    const unsigned ga = std::min(maxGa, static_cast<unsigned>(clampf(sp8 * 1.25f * specGain * boxCornerBoost, 0.0f, 1.0f) * (isBoxy ? 6.2f : 4.4f) + bd));
                    if (ga > 0u) s = ((s * (16u - ga) + specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            // #7 Neon Tetra magical bioluminescent electric-cyan + ruby shimmer in moonlit night tank!
            if (neonNightGlow > 0.01f) {
                const float dCyan = fabsf(uyLoc + 0.25f);
                if (dCyan < 0.24f) {
                    const float band = clampf((0.24f - dCyan) * (1.0f / 0.15f), 0.0f, 1.0f) * neonNightGlow;
                    const unsigned glA = std::min(14u, static_cast<unsigned>(band * 14.5f + bd));
                    if (glA > 0u) s = ((s * (16u - glA) + neonGlowPack * glA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                } else if (uxLoc < 0.28f && uyLoc > 0.04f && uyLoc < 0.62f) {
                    const unsigned rGlA = std::min(8u, static_cast<unsigned>(neonNightGlow * 7.8f + bd));
                    if (rGlA > 0u) s = ((s * (16u - rGlA) + neonRedPack * rGlA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (innerRimT > 0.0f) {
                const unsigned maxIr = (id == 20) ? 4u : 6u;
                const unsigned irA = std::min(maxIr, static_cast<unsigned>(innerRimT * float(maxIr) + 0.5f));
                if (irA > 0u) {
                    const uint32_t ip = (ny < -0.18f) ? inkTopPack : inkBotPack;
                    s = ((s * (16u - irA) + ip * irA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }
    }();
    if (subNowUs) { const uint32_t t = subNowUs(); gDrawProf->subBodyUs = t - subT0; subT0 = t; }

    // ===============================================================================================
    // Pass 3: 4A Full Original Storybook Faces — Tancho Crown, White-Sclera/Bead/Sleepy Eyes
    //         (Live 3D Gaze + Fog + Baby Boost), Blush Styles, Kissy Lips, Open D-Smile,
    //         Koi Barbels & Lionfish Eyebrow Horns!
    // ===============================================================================================
    // Tancho Koi (#19) crisp crimson crown dot with true 3D surface normal grazing fade (zero pop under ±30 deg pitch!)
    if (id == 19) {
        float kx = 0.0f, ky = 0.0f, kz = 0.0f;
        rotBodyPx(0.70f, -0.54f, 0.0f, kx, ky, kz);
        float knx = 0.0f, kny = 0.0f, knz = 0.0f;
        rotVecPx(0.70f / ax, -0.54f / by, 0.0f, knx, kny, knz);
        const float kNL2 = knx * knx + kny * kny + knz * knz;
        const float kDot = (kNL2 > 1e-8f) ? (knz * invSqrtFast(kNL2)) : 0.0f;
        const float kVis = clampf((kDot + 0.24f) * (1.0f / 0.42f), 0.24f, 1.0f);
        if (kVis > 0.04f) {
            uint16_t redCrown = applyTint(f3Rgb(236, 72, 58), rMap, gMap, bMap);
            if (fogA16 > 0u) blendPixel(redCrown, fogCol, fogA16);
            drawSoftEyeEllipse(p, float(cx) + kx * 0.92f, float(drawY) + ky * 0.92f,
                               std::max(1.2f, 2.6f * scale * (0.52f + 0.48f * kVis)), std::max(1.0f, 2.0f * scale * (0.48f + 0.52f * kVis)),
                               redCrown, 14.5f * kVis);
        }
    }

    // ===============================================================================================
    // Pass 3: 4A Full Original Storybook Faces — Per-Species White-Sclera / Bead / Closed-Lash Eyes
    //         (with Live 3D Gaze Tracking + Fog + Baby Boost), Blush Styles, Kissy Lips,
    //         Open D-Smile, Koi Barbels & Lionfish Eyebrow Horns!
    // ===============================================================================================
    uint16_t eyeInk   = inkCol;
    uint16_t eyeWhite = applyTint(f3Rgb(255, 254, 248), rMap, gMap, bMap);
    uint16_t eyeLidSh = applyTint(f3Rgb(176, 194, 218), rMap, gMap, bMap);
    const bool coolIris = (id == 1 || id == 7 || id == 8 || id == 9 || id == 20);
    uint16_t irisBounce = applyTint(coolIris ? f3Rgb(96, 180, 214) : f3Rgb(186, 142, 88), rMap, gMap, bMap);
    uint16_t starGold = applyTint(f3Rgb(255, 236, 118), rMap, gMap, bMap);
    const bool mega = puffAmt > 1.05f;
    // Clownfish (#3) has warm golden-yellow cheek dot; Beluga (#20) has soft pastel peach blush per beluga.png!
    uint16_t blushCol = applyTint(
        (id == 3 && !mega) ? f3Rgb(255, 208, 86)
        : (id == 20) ? f3Rgb(246, 168, 170)
        : (mega ? f3Rgb(255, 114, 134) : f3Rgb(255, 146, 168)),
        rMap, gMap, bMap);
    uint16_t mouthFill = applyTint(f3Rgb(255, 206, 196), rMap, gMap, bMap);
    if (fogA16 > 0u) {
        blendPixel(eyeInk, fogCol, fogA16);
        blendPixel(eyeWhite, fogCol, fogA16);
        blendPixel(eyeLidSh, fogCol, fogA16);
        blendPixel(irisBounce, fogCol, fogA16);
        blendPixel(starGold, fogCol, fogA16);
        blendPixel(blushCol, fogCol, fogA16);
        blendPixel(mouthFill, fogCol, fogA16);
    }
    const bool speciesWhiteSclera = (id == 0 || id == 1 || id == 2 || id == 6 || id == 7 ||
                                     id == 11 || id == 12 || id == 18 || id == 19);
    const float babyEyeMul = isBaby ? 1.35f : 1.0f;
    const float maxFryEye = std::max(1.15f, ry * 0.44f);
    const float rEyeF = inflatedPuffer
        ? clampf(ry * 0.19f, 1.8f, 4.0f)
        : std::min(maxFryEye, clampf(fs.eyeR * scale * babyEyeMul, 1.25f, 3.8f));
    const float frontBoost = clampf(syaw * 0.5f + 0.5f, 0.0f, 1.0f);

    for (int side = -1; side <= 1; side += 2) {
        const float exL = fs.eyeLx;
        const float eyL = fs.eyeLy;
        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
        float vis = 0.0f;
        float boxExSurf = 0.66f, boxEzSurf = float(side) * 0.66f;
        if (isBoxy) {
            // True 3D inset rounded pillow-cube corner visibility & surface anchor:
            // Eye sits cleanly inside the rounded front-side corner cushion (0.58 + 0.28*dir <= 0.86) so it stays
            // continuously visible from +90°->+5° AND 0°->-85° with smooth foreshortening, ZERO early vanishing,
            // ZERO silhouette overhang, and pitch-safe vertical margin under extreme +-0.52 rad pitch!
            const float fV = std::max(0.0f, syaw * cFP);
            const float sV = std::max(0.0f, float(side) * cyaw);
            const float v2 = fV * fV + sV * sV;
            vis = (v2 > 1e-6f) ? (v2 * invSqrtFast(v2)) : 0.0f;
            const float invV = (vis > 1e-4f) ? (1.0f / vis) : 0.0f;
            const float nxC = (vis > 1e-4f) ? (fV * invV) : 0.7071f;
            const float nzC = (vis > 1e-4f) ? (sV * invV) : 0.7071f;
            boxExSurf = 0.58f + 0.28f * nxC;
            boxEzSurf = float(side) * (0.58f + 0.28f * nzC);
            // Softly moderate extreme pitch climb on Boxfish eyes so they stay squarely inside the yellow pillow face!
            const float sFPBox = sFP * 0.62f;
            const float cFP2 = std::max(0.25f, 1.0f - sFPBox * sFPBox);
            const float cFPBox = cFP2 * invSqrtFast(cFP2);
            rotBoxSurfPx(boxExSurf, eyL, boxEzSurf, ax, by, cz, cFPBox, sFPBox, cyaw, syaw, cTilt, sTilt, wx, wy, wz);
        } else {
            // Tuck eyes subtly inward on narrow fish (Discus, Angelfish, Betta, Guppy, Tetra) and warmly inside
            // Baby Beluga's plump snowy cheeks in +90 deg Front view (ZERO bug-eyed outline collision!)
            const float rawEz = sqrtf(std::max(0.10f, 1.0f - exL * exL - eyL * eyL));
            const float ezCap = (id == 20) ? (fs.eyeLz - 0.04f * std::max(0.0f, syaw)) : (fs.eyeLz + 0.16f);
            const float ezL = float(side) * std::min(rawEz, ezCap);
            rotBodyPx(exL, eyL, ezL, wx, wy, wz);
            float enx = 0.0f, eny = 0.0f, enz = 0.0f;
            rotVecPx(exL / ax, eyL / by, ezL / cz, enx, eny, enz);
            const float eNLen2 = enx * enx + eny * eny + enz * enz;
            vis = (eNLen2 > 1e-8f) ? (enz * invSqrtFast(eNLen2)) : 0.0f;
        }
        const float eyeFade = isBoxy
            ? clampf((vis - 0.05f) * (1.0f / 0.15f), 0.0f, 1.0f)
            : clampf((vis - 0.10f) * (1.0f / 0.28f), 0.0f, 1.0f);
        if (eyeFade < 0.03f) continue;

        const float ecx = float(cx) + (isBoxy ? wx : (wx * 0.95f));
        const float ecy = float(drawY) + (isBoxy ? wy : (wy * 0.95f));
        if (ecx < 3.0f || ecx >= float(W - 3) || ecy < 28.0f || ecy >= float(H - 3)) continue;
        const float discOvalX = (id == 9) ? 0.78f : 1.0f;
        const float discOvalY = (id == 9) ? 1.12f : 1.0f;
        const float erxF = rEyeF * discOvalX * (isBoxy ? clampf(0.18f + vis * 0.82f, 0.24f, 1.00f)
                                                       : clampf(0.45f + vis * 0.58f, 0.45f, 1.02f));
        const float eryF = rEyeF * discOvalY;

        // Smooth sub-pixel rosy cheek blush underneath eye (with /// hatch strokes for Golden & Coral Puffers!)
        {
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            if (isBoxy) {
                const float sFPBox = sFP * 0.62f;
                const float cFPBox = sqrtf(std::max(0.25f, 1.0f - sFPBox * sFPBox));
                rotBoxSurfPx(boxExSurf - 0.04f, clampf(eyL + 0.34f, -0.72f, 0.68f), boxEzSurf,
                             ax, by, cz, cFPBox, sFPBox, cyaw, syaw, cTilt, sTilt, bxW, byW, bzW);
            } else {
                const float bxL = exL - (id == 20 ? 0.16f : 0.04f);
                const float byL = clampf(eyL + (id == 20 ? 0.22f : 0.28f), -0.80f, 0.78f);
                const float rawBz = sqrtf(std::max(0.10f, 1.0f - bxL * bxL - byL * byL));
                // Gently tuck Beluga (#20) pastel blush warmly inside the plump cheeks in +90 deg Front view!
                const float bzL = float(side) * ((id == 20) ? std::min(rawBz, 0.66f - 0.10f * std::max(0.0f, syaw)) : rawBz);
                rotBodyPx(bxL, byL, bzL, bxW, byW, bzW);
            }
            const float bCx = float(cx) + (isBoxy ? bxW : (bxW * 0.93f));
            const float bCy = float(drawY) + (isBoxy ? byW : (byW * 0.93f));
            const float brxF = (inflatedPuffer ? (mega ? 4.0f : 3.2f) : ((id == 20 ? 3.05f : (id == 9 ? 2.4f : 2.1f)) * scale))
                             * (isBoxy ? clampf(0.24f + vis * 0.76f, 0.26f, 1.0f) : clampf(0.45f + vis * 0.55f, 0.45f, 1.0f));
            const float bryF = inflatedPuffer ? (mega ? 2.6f : 1.9f) : ((id == 20 ? 2.20f : (id == 9 ? 1.55f : 1.25f)) * scale);
            const float baseBlush = (id == 6 && !inflatedPuffer && !rosyBlush) ? 3.2f
                                  : (id == 20 ? (8.6f - 2.2f * std::max(0.0f, syaw)) : (id == 9 ? 9.5f : 7.5f));
            const float baF = ((inflatedPuffer || rosyBlush || reaction > 0.25f)
                ? (id == 20 ? 9.0f : 11.5f) : (baseBlush + (glassPeek ? 2.0f * frontBoost : 0.8f * frontBoost))) * eyeFade;
            drawSoftEyeEllipse(p, bCx, bCy, brxF, bryF, blushCol, (id == 12 || id == 13) ? (baF * 0.55f) : baF);
            if ((id == 12 || id == 13) && scale >= 0.85f && eyeFade > 0.45f) {
                // Cute pink /// diagonal hatch blush matching golden-puffer.png & coral-puffer.png!
                const int icx = int(bCx + 0.5f), icy = int(bCy + 0.5f);
                const unsigned ha = static_cast<unsigned>(clampf(eyeFade * 12.0f, 4.0f, 13.0f));
                for (int h = -1; h <= 1; ++h) {
                    const int hx0 = icx + h * 2;
                    if (hx0 >= 1 && hx0 < W - 1 && icy >= 28 && icy < H - 1) {
                        blendPixel(p[icy * W + hx0], blushCol, ha);
                        blendPixel(p[(icy - 1) * W + (hx0 + 1)], blushCol, (ha * 3u) >> 2);
                    }
                }
            }
        }

        const int ex = int(ecx + 0.5f), ey = int(ecy + 0.5f);
        const int erx = isBoxy ? std::max(1, int(erxF * 0.78f + 0.20f)) : std::max(1, int(erxF + 0.35f));
        const unsigned eyeA = static_cast<unsigned>(eyeFade * 15.0f + 0.5f);
        const bool coralRestingSmile = (id == 13 && !inflatedPuffer && !sulky &&
                                        (napPose > 0.35f || eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Sleepy));

        // Live 3D eye gaze shift toward finger/pellets/whale (±0.6..1.1px scaled by vis!)
        const float gxShift = clampf(float(gazeX), -1.0f, 1.0f) * clampf(0.55f + 0.45f * vis, 0.45f, 1.0f) * clampf(erxF * 0.36f, 0.50f, 1.05f);
        const float gyShift = clampf(float(gazeY), -1.0f, 1.0f) * clampf(eryF * 0.32f, 0.45f, 0.90f);

        const bool cozyNapEyes = (napPose > 0.65f && eyeExpr == EyeExpr::Normal && !inflatedPuffer);
        if (coralRestingSmile) {
            // #13 Coral Puffer serene blissed-out downward-curved closed lashes (u u) + soft arched brow!
            for (int ox = -erx; ox <= erx; ++ox) {
                const int curve = (std::abs(ox) == erx) ? -1 : ((ox == 0) ? 1 : 0);
                if (ex + ox >= 0 && ex + ox < W && ey + curve >= 27 && ey + curve < H) {
                    blendPixel(p[(ey + curve) * W + (ex + ox)], eyeInk, eyeA);
                    if (std::abs(ox) < erx && ey + curve + 1 < H) {
                        blendPixel(p[(ey + curve + 1) * W + (ex + ox)], eyeInk, (eyeA * 2u) / 3u);
                    }
                }
            }
            if (eyeFade > 0.40f && ey - 3 >= 27) {
                for (int ox = -std::max(1, erx - 1); ox <= std::max(1, erx - 1); ++ox) {
                    const int byB = ey - 3 + (std::abs(ox) > 0 ? 1 : 0);
                    if (ex + ox >= 0 && ex + ox < W && byB >= 27 && byB < H) {
                        blendPixel(p[byB * W + (ex + ox)], eyeInk, (eyeA * 2u) / 3u);
                    }
                }
            }
        } else if (eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy || cozyNapEyes) {
            const bool happyArc = (eyeExpr == EyeExpr::Happy);
            const bool sleepyArc = (eyeExpr == EyeExpr::Sleepy || cozyNapEyes);
            for (int ox = -erx; ox <= erx; ++ox) {
                const int curve = happyArc ? (std::abs(ox) == erx ? 1 : (ox == 0 ? -1 : 0))
                                : sleepyArc ? (std::abs(ox) == erx ? 0 : 1)
                                : (ox == 0 ? 1 : 0);
                if (ex + ox >= 0 && ex + ox < W && ey + curve >= 27 && ey + curve < H) {
                    blendPixel(p[(ey + curve) * W + (ex + ox)], eyeInk, eyeA);
                    if (sleepyArc && std::abs(ox) < erx && ey + curve + 1 < H) {
                        blendPixel(p[(ey + curve + 1) * W + (ex + ox)], eyeInk, (eyeA >> 1));
                    }
                }
            }
        } else if (eyeExpr == EyeExpr::Starry) {
            drawSoftEyeEllipse(p, ecx, ecy, erxF, eryF, eyeInk, 15.0f * eyeFade);
            if (eyeFade > 0.4f) {
                const int sxE = std::max(1, std::min(W - 2, int(ecx + gxShift * 0.5f + 0.5f)));
                const int syE = std::max(28, std::min(H - 2, int(ecy + gyShift * 0.5f + 0.5f)));
                blendPixel(p[syE * W + sxE], eyeWhite, eyeA);
                blendPixel(p[syE * W + sxE - 1], starGold, eyeA);
                blendPixel(p[syE * W + sxE + 1], starGold, eyeA);
                blendPixel(p[(syE - 1) * W + sxE], starGold, eyeA);
                blendPixel(p[(syE + 1) * W + sxE], starGold, eyeA);
            }
        } else if (inflatedPuffer || eyeExpr == EyeExpr::Surprised || speciesWhiteSclera) {
            // Crisp Glossy Storybook White-Sclera Eye with upper-lid sclera shadow, jewel iris bounce & dual catchlights!
            const float rimPad = (id == 7 && scale < 1.0f) ? 0.48f : 0.60f;
            const float rimPadX = isBoxy ? (rimPad * clampf(0.45f + 0.55f * vis, 0.45f, 1.0f)) : rimPad;
            drawSoftEyeEllipse(p, ecx, ecy, erxF + rimPadX, eryF + rimPad, eyeInk, 13.5f * eyeFade);
            drawGlossyScleraEllipse(p, ecx, ecy, erxF, eryF, eyeWhite, eyeLidSh, 15.5f * eyeFade);
            // Slight forward-looking pupil bias (smoothly attenuated by vis on foreshortened Boxfish corner eyes!)
            const float boxTurnAtt = isBoxy ? clampf(vis * (1.20f * (1.0f - fabsf(syaw)) + 0.16f), 0.0f, 1.0f) : 1.0f;
            const float fwdBias = (gazeX == 0) ? (cyaw * (isBoxy ? 0.22f : 0.24f) * erxF * boxTurnAtt) : 0.0f;
            const float pupRx = std::max(0.55f, erxF * ((inflatedPuffer || eyeExpr == EyeExpr::Surprised) ? 0.48f : 0.56f));
            const float pupRy = std::max(0.85f, eryF * ((inflatedPuffer || eyeExpr == EyeExpr::Surprised) ? 0.48f : 0.58f));
            const float pCx = ecx + gxShift * 0.72f + fwdBias;
            const float pCy = ecy + gyShift * 0.72f;
            drawGlossyIrisEllipse(p, pCx, pCy, pupRx, pupRy, eyeInk, irisBounce, eyeWhite, 15.5f * eyeFade);
            // #12 Golden Puffer happy arched eyebrows!
            if (id == 12 && !sulky && !inflatedPuffer && eyeFade > 0.42f && ey - int(eryF) - 2 >= 27) {
                const int browY = ey - int(eryF + 2.0f);
                for (int ox = -std::max(1, erx - 1); ox <= std::max(1, erx - 1); ++ox) {
                    const int byB = browY + (std::abs(ox) > 0 ? 1 : 0);
                    if (ex + ox >= 0 && ex + ox < W && byB >= 27 && byB < H) {
                        blendPixel(p[byB * W + (ex + ox)], eyeInk, (eyeA * 3u) >> 2);
                    }
                }
            }
        } else {
            // Normal adorable chibi dark-berry glossy jewel eye with live 3D gaze shift, lower bounce glow & dual catchlights!
            if ((gazeX != 0 || gazeY != 0) && erxF >= 1.5f) {
                drawGlossyScleraEllipse(p, ecx - gxShift * 0.35f, ecy - gyShift * 0.35f, erxF, eryF, eyeWhite, eyeLidSh, 11.0f * eyeFade);
            }
            drawGlossyIrisEllipse(p, ecx + gxShift * 0.45f, ecy + gyShift * 0.45f, erxF, eryF, eyeInk, irisBounce, eyeWhite, 15.2f * eyeFade);
        }
        // Adorable furrowed brow slant when SulkyPout!
        if (sulky && eyeFade > 0.35f) {
            const int browY = ey - std::max(2, int(eryF + 1.2f));
            const int tiltDir = (cyaw >= 0.0f) ? 1 : -1;
            for (int ox = -erx; ox <= erx; ++ox) {
                const int byB = browY + ((ox * tiltDir > 0) ? 1 : 0);
                if (ex + ox >= 0 && ex + ox < W && byB >= 27 && byB < H) {
                    blendPixel(p[byB * W + (ex + ox)], eyeInk, eyeA);
                }
            }
        }
    }

    // #11 Lionfish: Twin cute striped 3D eyebrow horn-tentacles with cream bulb tips!
    if (id == 11) {
        uint16_t hornRed = applyTint(f3Rgb(236, 78, 54), rMap, gMap, bMap);
        uint16_t hornCrm = applyTint(f3Rgb(255, 240, 206), rMap, gMap, bMap);
        if (fogA16 > 0u) { blendPixel(hornRed, fogCol, fogA16); blendPixel(hornCrm, fogCol, fogA16); }
        for (int side = -1; side <= 1; side += 2) {
            const float sgn = float(side);
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            float txW = 0.0f, tyW = 0.0f, tzW = 0.0f;
            const float sway = fastSin(phase * 2.4f + sgn) * 0.08f;
            rotBodyPx(0.54f, -0.68f, sgn * 0.26f, bxW, byW, bzW);
            rotBodyPx(0.72f, -0.96f + sway, sgn * 0.36f, txW, tyW, tzW);
            for (int k = 1; k <= 6; ++k) {
                const float t = float(k) * (1.0f / 6.0f);
                const float arch = t * (1.0f - t) * 2.0f * scale;
                const float hx = float(cx) + bxW + (txW - bxW) * t + sTilt * arch;
                const float hy = float(drawY) + byW + (tyW - byW) * t - cTilt * arch;
                const int16_t hzQ = static_cast<int16_t>(clampf((bzW + (tzW - bzW) * t) * 64.0f, -31000.0f, 31000.0f));
                const float hr = (k == 6) ? (1.25f * scale) : (0.85f * scale);
                drawSoftEyeEllipse(p, hx, hy, hr + 0.5f, hr + 0.5f, eyeInk, 13.0f, &zBuf, hzQ);
                drawSoftEyeEllipse(p, hx, hy, hr, hr, (k & 1) ? hornRed : hornCrm, 15.0f, &zBuf, hzQ);
            }
        }
    }

    // Continuous 3D Snout Smile / Plump Kissy '3' Lips / Golden Puffer D-Smile / Yawn 'O' / Sulky Pout!
    {
        const float frontSyM = std::max(0.0f, syaw);
        const float mLat = (id == 20) ? (0.24f + 0.12f * frontSyM) : (id == 9 ? 0.14f : 0.16f);
        const bool yawnOpen = (stretchAmt > 0.28f);
        const bool sipOpen = (sipRem > 0.02f && fastSin(sipRem * 18.0f) > 0.10f);
        const bool isKissySpecies = (id == 18 || id == 6 || id == 11 || id == 13);
        const bool isDiscus3 = (id == 9);
        const bool isGoldenDSmile = (id == 12);
        const bool openO = inflatedPuffer || eatOpen > 0.20f || yawnOpen || sipOpen ||
                           (chewRem > 0.02f && fastSin(chewRem * 26.0f) > 0.15f);
        if (openO && !sulky) {
            float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
            if (isBoxy) rotBoxSurfPx(1.06f, mLat, 0.0f, ax, by, cz, cFP, sFP, cyaw, syaw, cTilt, sTilt, mxW, myW, mzW);
            else rotBodyPx(0.95f, mLat, 0.0f, mxW, myW, mzW);
            const float mFade = clampf((mzW * invRefR + 0.15f) * (1.0f / 0.32f), 0.0f, 1.0f);
            if (mFade > 0.04f) {
                const float mcx = float(cx) + (isBoxy ? mxW : (mxW * 0.95f));
                const float mcy = float(drawY) + (isBoxy ? myW : (myW * 0.95f));
                const bool wide = (mega || eatOpen > 0.55f || yawnOpen);
                const float visM = clampf(0.45f + (mzW * invRefR) * 0.65f, 0.45f, 1.0f);
                const float mouthSc = inflatedPuffer ? clampf(scale, 0.55f, 1.35f) : clampf(scale, 0.48f, 1.35f);
                const float mrx = (wide ? 2.4f : (inflatedPuffer ? 2.1f : (sipOpen ? 1.25f : 1.7f))) * mouthSc * visM;
                const float mry = (wide ? 2.3f : (inflatedPuffer ? 1.9f : (sipOpen ? 1.05f : 1.3f))) * mouthSc;
                MicroZBuf *const mZBuf = isBoxy ? &zBuf : nullptr;
                const int16_t mZQ = isBoxy ? static_cast<int16_t>(clampf(mzW * 64.0f + 48.0f, -31000.0f, 31000.0f)) : 0;
                drawSoftEyeEllipse(p, mcx, mcy, mrx, mry, eyeInk, 15.0f * mFade, mZBuf, mZQ);
                drawSoftEyeEllipse(p, mcx, mcy, std::max(0.45f, mrx - 0.65f), std::max(0.45f, mry - 0.65f), mouthFill, 15.0f * mFade, mZBuf, mZQ);
            }
        } else if (isKissySpecies && !sulky) {
            // Adorable 3D protruding plump twin-lobed kissy duck-lips ('3'/heart) — Z-buffered & morphing smoothly on #18 Boxfish!
            float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
            if (isBoxy) {
                const float lipOut = 1.09f - 0.05f * fabsf(syaw);
                rotBoxSurfPx(lipOut, mLat, 0.0f, ax, by, cz, cFP, sFP, cyaw, syaw, cTilt, sTilt, mxW, myW, mzW);
            } else {
                const float lipOut = (id == 6 || id == 11 || id == 12) ? 1.07f : (id == 13 ? 1.05f : 1.02f);
                rotBodyPx(lipOut, mLat, 0.0f, mxW, myW, mzW);
            }
            const float mFade = isBoxy
                ? clampf((syaw + 0.42f) * (1.0f / 0.34f), 0.0f, 1.0f)
                : clampf((mzW * invRefR + 0.54f) * (1.0f / 0.48f), 0.0f, 1.0f);
            if (mFade > 0.04f) {
                const float mcx = float(cx) + (isBoxy ? mxW : (mxW * 0.97f));
                const float mcy = float(drawY) + (isBoxy ? myW : (myW * 0.97f));
                const float boxFrontVis = std::max(0.0f, syaw);
                const float visM = clampf(0.72f + (mzW * invRefR) * 0.34f, 0.68f, 1.05f);
                const float lipBase = ((id == 6 || id == 11) ? 1.92f : (id == 12 ? 1.62f : (id == 13 ? 1.42f : 1.32f))) * scale;
                const float lrx = isBoxy ? ((2.15f - 0.32f * boxFrontVis) * scale) : (lipBase * visM);
                const float lry = isBoxy ? ((1.38f - 0.12f * boxFrontVis) * scale) : (lipBase * 0.68f);
                uint16_t lipCol = applyTint(
                    (id == 18) ? f3Rgb(252, 114, 68)
                    : (id == 6 || id == 12) ? f3Rgb(252, 184, 72)
                    : (id == 13) ? f3Rgb(250, 128, 148)
                    : f3Rgb(248, 134, 176),
                    rMap, gMap, bMap);
                uint16_t lipHi = applyTint(f3Rgb(255, 224, 206), rMap, gMap, bMap);
                if (fogA16 > 0u) { blendPixel(lipCol, fogCol, fogA16); blendPixel(lipHi, fogCol, fogA16); }
                const float sepY = lry * (isBoxy ? (0.58f - 0.10f * boxFrontVis) : 0.60f);
                const float sepDx = sTilt * sepY, sepDy = cTilt * sepY;
                MicroZBuf *const lZBuf = isBoxy ? &zBuf : nullptr;
                const int16_t lipWzQ = isBoxy ? static_cast<int16_t>(clampf(mzW * 64.0f + 48.0f, -31000.0f, 31000.0f)) : 0;
                // Upper & lower plump kissy lobes with crisp navy crayon outline + sunlit glint + sweet crease!
                drawSoftEyeEllipse(p, mcx + sepDx, mcy - sepDy, lrx + 0.68f, lry + 0.62f, eyeInk, 14.5f * mFade, lZBuf, lipWzQ);
                drawSoftEyeEllipse(p, mcx - sepDx, mcy + sepDy, lrx + 0.68f, lry + 0.62f, eyeInk, 14.5f * mFade, lZBuf, lipWzQ);
                drawSoftEyeEllipse(p, mcx + sepDx, mcy - sepDy, std::max(0.5f, lrx - 0.1f), std::max(0.45f, lry - 0.1f), lipCol, 15.5f * mFade, lZBuf, lipWzQ);
                drawSoftEyeEllipse(p, mcx - sepDx, mcy + sepDy, std::max(0.5f, lrx - 0.1f), std::max(0.45f, lry - 0.1f), lipCol, 15.5f * mFade, lZBuf, lipWzQ);
                if (isBoxy && scale >= 0.85f) {
                    drawSoftEyeEllipse(p, mcx + sepDx * 1.05f - lrx * 0.22f, mcy - sepDy * 1.05f - lry * 0.18f,
                                       std::max(0.45f, lrx * 0.34f), std::max(0.4f, lry * 0.30f), lipHi, 10.0f * mFade, lZBuf, lipWzQ);
                }
                const int icx = int(mcx + 0.5f), icy = int(mcy + 0.5f);
                const unsigned crA = static_cast<unsigned>(13.5f * mFade);
                if (icx >= 2 && icx < W - 2 && icy >= 28 && icy < H - 1 && (!lZBuf || lZBuf->test(icx, icy, lipWzQ, 96))) {
                    blendPixel(p[icy * W + icx], eyeInk, crA);
                    if (isBoxy) {
                        // Crisp inward horizontal crease matching boxfish.png ('<' in side view, compact pucker dimple in front!)
                        const int dirX = (cyaw >= 0.0f) ? -1 : 1;
                        if (fabsf(cyaw) > 0.28f) {
                            const int px1 = icx + int(float(dirX) * cTilt + 0.5f * (dirX > 0 ? 1.0f : -1.0f));
                            const int py1 = icy + int(float(dirX) * sTilt);
                            if (px1 >= 1 && px1 < W - 1 && py1 >= 27 && py1 < H && lZBuf->test(px1, py1, lipWzQ, 96)) {
                                blendPixel(p[py1 * W + px1], eyeInk, crA);
                            }
                        } else if (lZBuf->test(icx + 1, icy, lipWzQ, 96)) {
                            blendPixel(p[icy * W + (icx + 1)], eyeInk, (crA * 3u) >> 2);
                        }
                    }
                }
            }
        } else if (isDiscus3 && !sulky) {
            // #9 Discus adorable tiny chibi '3' kissy pout (100% left/right yaw-symmetric + tilt-aligned!)
            float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
            rotBodyPx(0.98f, mLat, 0.0f, mxW, myW, mzW);
            const float mFade = clampf((mzW * invRefR + 0.12f) * (1.0f / 0.30f), 0.0f, 1.0f);
            if (mFade > 0.05f) {
                const float mcx = float(cx) + mxW * 0.96f;
                const float mcy = float(drawY) + myW * 0.96f;
                const float r3 = std::max(0.75f, 1.15f * scale);
                const float d3x = sTilt * r3 * 0.65f, d3y = cTilt * r3 * 0.65f;
                drawSoftEyeEllipse(p, mcx + d3x, mcy - d3y, r3, r3 * 0.85f, eyeInk, 14.0f * mFade);
                drawSoftEyeEllipse(p, mcx - d3x, mcy + d3y, r3, r3 * 0.85f, eyeInk, 14.0f * mFade);
                uint16_t mintC = applyTint(f3Rgb(136, 234, 202), rMap, gMap, bMap);
                if (fogA16 > 0u) blendPixel(mintC, fogCol, fogA16);
                const float inDx = -cyaw * r3 * 0.45f * cTilt;
                const float inDy = -cyaw * r3 * 0.45f * sTilt;
                drawSoftEyeEllipse(p, mcx + d3x + inDx, mcy - d3y + inDy, r3 * 0.55f, r3 * 0.45f, mintC, 12.0f * mFade);
                drawSoftEyeEllipse(p, mcx - d3x + inDx, mcy + d3y + inDy, r3 * 0.55f, r3 * 0.45f, mintC, 12.0f * mFade);
            }
        } else if (isGoldenDSmile && !sulky) {
            // #12 Golden Puffer continuous 360-deg joyful open pink D-smile (ZERO 47-deg snap!)
            float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
            rotBodyPx(0.97f, mLat + 0.03f, 0.0f, mxW, myW, mzW);
            const float mFade = clampf((mzW * invRefR + 0.52f) * (1.0f / 0.44f), 0.0f, 1.0f);
            if (mFade > 0.05f) {
                const float mcx = float(cx) + mxW * 0.95f;
                const float mcy = float(drawY) + myW * 0.95f;
                const float visM = clampf(0.46f + (mzW * invRefR) * 0.54f, 0.42f, 1.0f);
                const float drx = 2.25f * scale * visM;
                const float dry = 1.80f * scale * (0.78f + 0.22f * visM);
                uint16_t tonguePink = applyTint(f3Rgb(252, 136, 158), rMap, gMap, bMap);
                if (fogA16 > 0u) blendPixel(tonguePink, fogCol, fogA16);
                drawSoftEyeEllipse(p, mcx, mcy, drx + 0.55f, dry + 0.50f, eyeInk, 14.0f * mFade);
                drawSoftEyeEllipse(p, mcx, mcy + 0.2f, std::max(0.50f, drx - 0.15f), std::max(0.42f, dry - 0.2f), tonguePink, 15.0f * mFade);
                const int yt = int(mcy - dry * 0.55f);
                if (yt >= 27 && yt < H) {
                    const int x0 = std::max(1, int(mcx - drx)), x1 = std::min(W - 2, int(mcx + drx));
                    for (int px = x0; px <= x1; ++px) blendPixel(p[yt * W + px], eyeInk, static_cast<unsigned>(13.5f * mFade));
                }
            }
        } else {
            // Soft pastel sky-blue upper-lip contour hint ONLY on near-side profile (0..45 deg) of Beluga (#20) — spotless in +65/+90 deg Front!
            if (id == 20 && !sulky && fabsf(cyaw) > 0.72f) {
                uint16_t lipCrease = applyTint(f3Rgb(186, 224, 246), rMap, gMap, bMap);
                if (fogA16 > 0u) blendPixel(lipCrease, fogCol, fogA16);
                const float cVis = clampf((fabsf(cyaw) - 0.72f) * (1.0f / 0.25f), 0.0f, 1.0f);
                const unsigned creaseA = static_cast<unsigned>(cVis * 5.0f + 0.5f);
                if (creaseA > 0u) {
                    const float sideSign = (cyaw >= 0.0f) ? 1.0f : -1.0f;
                    for (int k = 0; k < 4; ++k) {
                        const float t = float(k) * (1.0f / 3.0f);
                        const float lx = 0.76f + t * 0.22f;
                        const float ly = 0.05f - t * (1.0f - t) * 0.08f;
                        const float lz = sideSign * (0.42f * (1.0f - t * 0.65f));
                        float cxW = 0.0f, cyW = 0.0f, czW = 0.0f;
                        rotBodyPx(lx, ly, lz, cxW, cyW, czW);
                        const int px = cx + int(cxW * 0.96f + 0.5f);
                        const int py = drawY + int(cyW * 0.96f + 0.5f);
                        if (px >= 1 && px < W - 1 && py >= 27 && py < H - 1) {
                            blendPixel(p[py * W + px], lipCrease, creaseA);
                        }
                    }
                }
            }
            const int nPts = (id == 20) ? 17 : 5;
            const float halfAng = (id == 20) ? (0.84f - 0.28f * frontSyM) : 0.42f;
            int prevX = -999, prevY = -999;
            for (int k = 0; k < nPts; ++k) {
                const float t = (float(k) / float(nPts - 1)) * 2.0f - 1.0f;
                const float a = t * halfAng;
                const float lx = fastCos(a) * (id == 20 ? (0.98f + 0.08f * fabsf(cyaw) * (1.0f - t * t)) : 0.96f);
                const float lz = fastSin(a) * (id == 20 ? (0.58f - 0.10f * frontSyM) : 0.72f);
                // SulkyPout flips the mouth curve into a cute downturned pout; Beluga (#20) sweeps in a joyful rounded
                // crescent grin beneath its soft blunt lip (0 deg beluga.png!) and a sweet wide gentle '◡' smile below eyes at +90 deg!
                const float arcSign = sulky ? -1.0f : 1.0f;
                const float sideDip = (0.14f * fastSin(fabsf(t) * 2.55f) - 0.03f) * fabsf(cyaw);
                const float frontU  = 0.075f * (1.0f - t * t) * (1.0f - fabsf(cyaw));
                const float belSmileCurve = sideDip + frontU - 0.025f * t * t;
                const float ly = mLat + arcSign * (id == 20 ? belSmileCurve : ((1.0f - t * t) * 0.08f)) + (sulky ? 0.04f : (id == 20 ? 0.04f : -0.05f));
                float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
                rotBodyPx(lx, ly, lz, mxW, myW, mzW);
                float mnx = 0.0f, mny = 0.0f, mnz = 0.0f;
                rotVecPx(lx / ax, ly / by, lz / cz, mnx, mny, mnz);
                const float mNL2 = mnx * mnx + mny * mny + mnz * mnz;
                const float mFloor = (id == 20) ? -0.06f : 0.02f;
                const float mFade = clampf(((mNL2 > 1e-8f ? mnz * invSqrtFast(mNL2) : 0.0f) - mFloor) * (1.0f / 0.24f), 0.0f, 1.0f);
                if (mFade > 0.05f) {
                    const int mx = cx + int(mxW * (id == 20 ? 0.98f : 0.96f) + 0.5f);
                    const int my = drawY + int(myW * (id == 20 ? 0.98f : 0.96f) + 0.5f);
                    const unsigned ma = static_cast<unsigned>(mFade * 15.0f + 0.5f);
                    if (mx >= 2 && mx < W - 2 && my >= 27 && my < H - 2) {
                        if (mx != prevX || my != prevY) {
                            blendPixel(p[my * W + mx], eyeInk, ma);
                            if (id == 20 && my + 1 < H - 1 && fabsf(cyaw) > 0.35f) {
                                const unsigned dropA = static_cast<unsigned>(float(ma) * 0.36f * fabsf(cyaw) + 0.5f);
                                if (dropA > 0u) blendPixel(p[(my + 1) * W + mx], eyeInk, dropA);
                            }
                            if (prevX != -999 && std::abs(mx - prevX) <= 4 && std::abs(my - prevY) <= 4 &&
                                (std::abs(mx - prevX) > 1 || std::abs(my - prevY) > 1)) {
                                blendPixel(p[((prevY + my) >> 1) * W + ((prevX + mx) >> 1)], eyeInk, (ma * 13u) / 14u);
                            }
                            prevX = mx; prevY = my;
                        }
                    }
                } else {
                    prevX = -999;
                }
            }
        }
    }

    // #19 Tancho Kohaku Koi: Twin crisp graceful curling 3D barbels (whiskers) clearly legible at 0/35 deg!
    if (id == 19) {
        uint16_t barbCrm = applyTint(f3Rgb(255, 250, 238), rMap, gMap, bMap);
        if (fogA16 > 0u) blendPixel(barbCrm, fogCol, fogA16);
        for (int side = -1; side <= 1; side += 2) {
            const float sgn = float(side);
            const float sway = fastSin(phase * 2.5f + sgn * 1.2f) * 0.09f;
            float b0x = 0.0f, b0y = 0.0f, b0z = 0.0f;
            float b1x = 0.0f, b1y = 0.0f, b1z = 0.0f;
            float b2x = 0.0f, b2y = 0.0f, b2z = 0.0f;
            rotBodyPx(0.90f, 0.22f, sgn * 0.34f, b0x, b0y, b0z);
            rotBodyPx(0.98f, 0.50f + sway * 0.5f, sgn * 0.72f, b1x, b1y, b1z);
            rotBodyPx(0.76f, 0.66f + sway, sgn * 1.06f, b2x, b2y, b2z);
            for (int k = 1; k <= 10; ++k) {
                const float t = float(k) * (1.0f / 10.0f);
                const float omt = 1.0f - t;
                const float wx = omt * omt * b0x + 2.0f * omt * t * b1x + t * t * b2x;
                const float wy = omt * omt * b0y + 2.0f * omt * t * b1y + t * t * b2y;
                const float wz = omt * omt * b0z + 2.0f * omt * t * b1z + t * t * b2z;
                const int px = cx + int(wx + 0.5f);
                const int py = drawY + int(wy + 0.5f);
                const int16_t bzQ = static_cast<int16_t>(clampf(wz * 64.0f, -31000.0f, 31000.0f));
                if (px >= 1 && px < W - 1 && py >= 28 && py < H - 1 && zBuf.test(px, py, bzQ, 96)) {
                    blendPixel(p[(py + 1) * W + px], eyeInk, 14u);
                    if (k < 8) blendPixel(p[(py - 1) * W + px], eyeInk, 9u);
                    blendPixel(p[py * W + px], (k < 9) ? barbCrm : eyeInk, 15u);
                }
            }
        }
    }

    // Pass 4: Single-Pass Micro Z-Buffered 3D Fins, Tail & True Z-Buffered Puffer Spines (ZERO occlusion pop at ALL 360 deg!)
    if (subNowUs) { const uint32_t t = subNowUs(); gDrawProf->subFaceUs = t - subT0; subT0 = t; }
    {
    // ===============================================================================================
    // Single-Pass Anti-Folding Sculpted 3D UV Tail + 3D Peduncle Cone (Z-Buffered, ZERO hemisphere pop!)
    // ===============================================================================================
    const auto drawSculptedTail3D = [&]() __attribute__((noinline)) {
        const bool isBeluga = (fs.finKind == FrontFinKind::BelugaNone);
        const bool isGuppy  = (fs.finKind == FrontFinKind::GuppyMosaic);
        const bool isVeil   = (fs.finKind == FrontFinKind::VeilSilk);
        const bool isSoftSilk = (isGuppy || isVeil || id == 8 || id == 7 || id == 9 || id == 11);

        const bool isCompactTail = (id == 1 || id == 3 || id == 4 || id == 6 || id == 7 || id == 9 ||
                                    id == 11 || id == 12 || id == 13 || id == 18);
        const bool isGoldTwin = (id == 0);
        const bool hdMesh = hdMode;
        const bool tinyFish = (isBaby || scale < 0.65f);
        const bool farMidTail = (!hdMesh && !tinyFish && lit != nullptr && lit->depthZ < 0.60f);
        const int Nu = tinyFish ? 1 : (farMidTail ? 2 : (isGoldTwin ? (hdMesh ? 4 : 2) : (isCompactTail ? (hdMesh ? 4 : 2) : (hdMesh ? 6 : 3))));
        const int Nv = tinyFish ? 2 : (farMidTail ? 3 : (isGoldTwin ? (hdMesh ? 6 : 4) : (isCompactTail ? (hdMesh ? 5 : 3) : (hdMesh ? 7 : 4))));
        constexpr int MaxNu = 6;
        const int NbU = hdMesh ? 4 : 3;
        const int NbV = hdMesh ? 8 : 6;

        // Beluga pitch-safe rear-tail rotation: 100% rigid lockstep with body pitch at 0°/180° (|cyaw|=1),
        // smoothly moderated in rear views (|cyaw|->0) so steep climbs NEVER collapse the fluke into a 1px needle
        // and steep dives NEVER detach the fluke above the rump!
        const float absCyTail = fabsf(cyaw);
        const float belPitchT = pitchRad * (0.28f + 0.72f * absCyTail * absCyTail);
        const float belCpT = (fabsf(belPitchT) > 0.005f) ? fastCos(belPitchT) : 1.0f;
        const float belSpT = (fabsf(belPitchT) > 0.005f) ? fastSin(belPitchT) : 0.0f;
        const auto rotBelTailPx = [&](float ox, float oy, float oz, float &wxPx, float &wyPx, float &wzPx) {
            const float px = ox * belCpT + oy * belSpT;
            const float py = -ox * belSpT + oy * belCpT;
            const float yx = px * cyaw - oz * syaw;
            const float yz = px * syaw + oz * cyaw;
            wxPx = yx * croll - py * sroll;
            wyPx = yx * sroll + py * croll;
            wzPx = yz;
        };
        // Delayed front-tuck ramps for Beluga: fluke remains lush & clearly visible across 0°..42° (ZERO 20°->38° vanish!),
        // then smoothly tucks behind the round melon as the whale turns head-on (+52°..+90°).
        const float belArchT = clampf((syaw - 0.50f) * (1.0f / 0.46f), 0.0f, 1.0f);
        const float belFrontDrop = belArchT * belArchT * (3.0f - 2.0f * belArchT);
        const float belLenT = clampf((syaw - 0.52f) * (1.0f / 0.44f), 0.0f, 1.0f);
        const float belFrontTuck = belLenT * belLenT * (3.0f - 2.0f * belLenT);
        const float belSpanT = clampf((syaw - 0.28f) * (1.0f / 0.66f), 0.0f, 1.0f);
        const float belFrontSpan = belSpanT * belSpanT * (3.0f - 2.0f * belSpanT);

        // Graceful, phase-locked, non-self-folding traveling 3D S-wave modulated by swimEffort, turnWhip & napPose!
        const float effortMul = (0.78f + 0.52f * swimEffort) * (1.0f - 0.65f * napPose);
        const float tailFreq = (id == 18) ? 2.40f : (isGuppy ? 1.85f : (isBeluga ? 1.65f : 1.55f));
        const float tailWaveK = isGuppy ? 2.75f
                              : (id == 2) ? 2.50f
                              : (id == 0 || id == 19) ? 2.45f
                              : (id == 18 || isPuffer(id)) ? 2.20f
                              : 2.35f;
        const float tailLen = (inflatedPuffer ? 6.2f : fs.tailLenPx) * scEff * (inflatedPuffer ? 0.60f : 1.0f);
        const float ampZ = (inflatedPuffer ? 2.5f
                          : isPuffer(id) ? 3.0f
                          : isGuppy ? 4.2f
                          : (id == 2) ? 5.4f
                          : (id == 0) ? 4.8f
                          : (id == 19) ? 4.8f
                          : (id == 8) ? 4.2f
                          : (id == 4) ? 4.0f
                          : (id == 1 || id == 3 || id == 11) ? 3.8f
                          : (id == 9) ? 3.4f
                          : (id == 18) ? 3.4f
                          : isBeluga ? 1.4f
                          : 3.6f) * scEff * effortMul;

        const float rootX = (isBeluga ? -0.92f : -0.88f) * ax;
        const float rawSweep = fastSin(phase * tailFreq);
        const float pedWave0 = isBeluga ? (-belKin.flukeBeat * 1.95f * scEff)
                                        : (rawSweep * ampZ * 0.20f + turnWhip * 1.1f * scEff);

        // S1 Stack Safety: reuse off-stack PSRAM meshScratch (saves ~576 B from loopTask 8 KB stack!)
        auto &vBuf = cache->meshScratch;

        // 1A. Tapered 3D Caudal Peduncle Cone Frustum (skip sub-pixel frustum on tiny baby fish -> 4x faster baby tails!)
        if (!tinyFish) {
            const uint16_t rawPedTop = (id == 1) ? f3Rgb(255, 224, 42) : cache->skin[slot][(SkinH / 3) * SkinW + (SkinW / 16)];
            const uint16_t rawPedBot = (id == 1) ? f3Rgb(255, 214, 34) : cache->skin[slot][(SkinH * 2 / 3) * SkinW + (SkinW / 16)];
            const uint16_t pedTopC = rMap ? applyTint(rawPedTop, rMap, gMap, bMap) : rawPedTop;
            const uint16_t pedBotC = rMap ? applyTint(rawPedBot, rMap, gMap, bMap) : rawPedBot;
            // Seamless warm milk-ivory whale tail stock (matches Beluga's snowy rump with ZERO circular ring scar in rear views!)
            const uint16_t belPedTop = applyTint(f3Rgb(255, 254, 248), rMap, gMap, bMap);
            const uint16_t belPedBot = applyTint(f3Rgb(238, 250, 255), rMap, gMap, bMap);
            const float pScale = (isGuppy || id == 7) ? 0.36f : (id == 18 || isPuffer(id) ? 0.34f : (isBeluga ? 0.78f : 0.44f));
            static constexpr float c4[4] = {1.0f, 0.0f, -1.0f, 0.0f};
            static constexpr float s4[4] = {0.0f, 1.0f,  0.0f, -1.0f};
            static constexpr float c6[6] = {1.0f, 0.5f, -0.5f, -1.0f, -0.5f, 0.5f};
            static constexpr float s6[6] = {0.0f, 0.866025f, 0.866025f, 0.0f, -0.866025f, -0.866025f};
            static constexpr float c8[8] = {1.0f, 0.707107f, 0.0f, -0.707107f, -1.0f, -0.707107f, 0.0f, 0.707107f};
            static constexpr float s8[8] = {0.0f, 0.707107f, 1.0f,  0.707107f,  0.0f, -0.707107f, -1.0f, -0.707107f};

            TriShaderParams pedSh{};
            pedSh.kind = TriShaderKind::Peduncle;
            pedSh.colA = isBeluga ? belPedTop : pedTopC;
            pedSh.colB = isBeluga ? belPedBot : pedBotC;
            pedSh.specMul = isBeluga ? 0.42f : 0.60f;
            pedSh.sssBase = 0.0f;

            const bool quadPed = (!isBeluga && (tinyFish || (isCompactTail && !hdMesh)));
            const int nSides = isBeluga ? 8 : (quadPed ? 4 : 6);
            const int pedSegs = isBeluga ? 3 : 1;
            const float *cTbl = isBeluga ? c8 : (quadPed ? c4 : c6);
            const float *sTbl = isBeluga ? s8 : (quadPed ? s4 : s6);
            for (int seg = 0; seg < pedSegs; ++seg) {
                float ringWz[2][8];
                for (int r = 0; r < 2; ++r) {
                    const float sf = isBeluga ? (float(seg + r) / float(pedSegs)) : float(r);
                    const float sf2 = sf * sf;
                    const float plx = isBeluga ? ((-0.32f - sf * (0.68f - 0.32f * belFrontTuck)) * ax) : ((-0.60f - sf * 0.34f) * ax);
                    const float uNeg = clampf(-plx / std::max(4.0f, ax), 0.0f, 1.0f);
                    const float flexC = uNeg * uNeg;
                    // Smooth organic teardrop taper from streamlined whale waist (sf=0) into slender curved whale wrist (sf=1)!
                    const float rY = pScale * by * (isBeluga ? (0.94f - 0.56f * sf + 0.04f * sf2) : (0.96f - sf * 0.56f));
                    const float rZ = pScale * cz * (isBeluga ? (0.86f - 0.48f * sf + 0.04f * sf2) : (0.86f - sf * 0.56f));
                    // Graceful streamlined whale tail stock flowing seamlessly out of waist (ZERO pinch notch at -45°!)
                    const float cyOff = (isBeluga ? ((0.03f - 0.10f * sf - 0.21f * sf2) * by * (1.0f - 0.90f * belFrontDrop) - pedWave0 * sf * 0.22f * (1.0f - 0.92f * belFrontDrop)) : 0.0f) + spineFlexY * flexC;
                    const float czOff = (isBeluga ? 0.0f : (pedWave0 * sf)) + spineFlexZ * flexC;
                    for (int k = 0; k < nSides; ++k) {
                        const float lyP = cyOff + sTbl[k] * rY;
                        const float lzP = czOff + cTbl[k] * rZ;
                        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                        if (isBeluga) rotBelTailPx(plx, lyP, lzP, wx, wy, wz);
                        else rotVecPx(plx, lyP, lzP, wx, wy, wz);
                        const float wzN = wz * invRefR;
                        ringWz[r][k] = wz;
                        const float persp = clampf(1.0f + wzN * 0.10f, 0.90f, 1.12f);
                        float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
                        // Smooth curved-tube radial normals melting seamlessly into snowy rump with ZERO circular ring scar!
                        const float belNx = -0.54f + 0.16f * sf;
                        const float belNy = sTbl[k] * 0.72f - 0.14f;
                        const float belNz = cTbl[k] * 0.78f;
                        if (isBeluga) rotBelTailPx(belNx, belNy, belNz, wnx, wny, wnz);
                        else rotVecPx(-0.42f, sTbl[k] * 0.86f, cTbl[k] * 0.86f, wnx, wny, wnz);
                        const float smoothAo = isBeluga
                            ? clampf(0.02f - wzN * 0.04f, 0.0f, 0.06f)
                            : (clampf(0.06f - wzN * 0.08f, 0.0f, 0.18f) + (1.0f - sf) * 0.16f);
                        vBuf.cone[r][k] = {float(cx) + wx * persp, float(drawY) + wy * persp,
                                           sf, sTbl[k], wnx, wny, wnz, smoothAo, wz};
                    }
                }
                int fOrd[8] = {0, 1, 2, 3, 4, 5, 6, 7};
                float fZ[8];
                for (int k = 0; k < nSides; ++k) {
                    const int kn = (k + 1) % nSides;
                    fZ[k] = 0.25f * (ringWz[0][k] + ringWz[0][kn] + ringWz[1][k] + ringWz[1][kn]);
                }
                for (int a = 1; a < nSides; ++a) {
                    const int key = fOrd[a];
                    const float kz = fZ[key];
                    int b = a - 1;
                    while (b >= 0 && fZ[fOrd[b]] > kz) { fOrd[b + 1] = fOrd[b]; --b; }
                    fOrd[b + 1] = key;
                }
                // Crisp outer silhouette ink ONLY on side/front-3/4 exposed tail stock (fades cleanly to 0 in rear views so ZERO butt-ring at -65/-90°!):
                const float rPosP = clampf(-syaw, 0.0f, 1.0f);
                const float rearHideP = rPosP * rPosP * (3.0f - 2.0f * rPosP);
                const float sideMaskP = clampf((absCyTail - 0.34f) * (1.0f / 0.42f), 0.0f, 1.0f) * (1.0f - rearHideP) * (1.0f - 0.88f * belFrontTuck);
                const float pedSilInk = !isBeluga ? 0.0f
                    : (seg == 0) ? 0.0f
                    : (seg == 1) ? (0.48f * sideMaskP)
                    : (0.52f * sideMaskP);
                const int16_t pedZBias = (isBeluga && seg == 0) ? 10 : 18;
                for (int fi = 0; fi < nSides; ++fi) {
                    const int k = fOrd[fi];
                    const int kn = (k + 1) % nSides;
                    if (!isBeluga && (vBuf.cone[0][k].nz + vBuf.cone[1][k].nz + vBuf.cone[1][kn].nz + vBuf.cone[0][kn].nz) < -0.50f) continue;
                    rasterTri3D(p, vBuf.cone[0][k], vBuf.cone[1][k], vBuf.cone[1][kn], scBody, pedSh, &zBuf, true, pedZBias, pedSilInk);
                    rasterTri3D(p, vBuf.cone[0][k], vBuf.cone[1][kn], vBuf.cone[0][kn], scBody, pedSh, &zBuf, true, pedZBias, pedSilInk);
                }
            }
        }

        // 1B. Baby Beluga (id == 20): Plump Double-Sided Pillowy Snowy Whale Heart-Fluke!
        if (isBeluga) {
            const uint16_t belugaTop = applyTint(f3Rgb(255, 255, 249), rMap, gMap, bMap);
            const uint16_t belugaMid = applyTint(f3Rgb(250, 254, 255), rMap, gMap, bMap);
            const uint16_t belugaBot = applyTint(f3Rgb(226, 244, 254), rMap, gMap, bMap);
            const uint16_t belugaRim = applyTint(f3Rgb(76, 112, 152), rMap, gMap, bMap);
            const float rPos = clampf(-syaw, 0.0f, 1.0f);
            const float rearShow = rPos * rPos * (3.0f - 2.0f * rPos);
            // Phase-locked cetacean fluke beat driven by computeBelugaSwimKinematics (always plump open heart-fluke!)
            const float beatY = -belKin.flukeBeat * 1.45f * scEff * (1.0f - 0.94f * belFrontDrop);
            // Graceful broad whale heart-fluke span (+22% enlarged Baby Beluga hero!)
            const float flukeSpan = (13.4f - 6.4f * belFrontSpan) * scEff;
            const float flukeChord = (13.6f * (1.0f - 0.42f * belFrontTuck)) * scEff;
            const float belRootX = (-0.96f + 0.24f * belFrontTuck) * ax;
            // Smooth C1 side-cant across all 360 deg (lush twin-wing at 0°..38°, gentle horizontal heart at -45°/-90°!)
            const float sideCant = cyaw * absCyTail * (1.0f - 0.68f * rPos);
            const float sideOnly = fabsf(sideCant);
            // Climb counter-cant guard in rear views prevents extreme climbing pitch (-0.46) from tilting the fluke edge-on!
            const float climbGuard = std::max(0.0f, pitchRad) * (0.16f + 0.30f * rearShow);

            const auto evalBelugaVert = [&](float u, float v, TriVert3D &out, float &outWz) {
                const float av = fabsf(v);
                const float av2 = av * av;
                const float av4 = av2 * av2;
                // Plump heart-petal span envelope: tapers snugly into the curved whale ankle at u=0, blooms plush & wide at u~0.60!
                const float uEnv = 0.40f + 0.60f * fastSin(clampf(u * 2.02f, 0.0f, 2.45f));
                const float halfSpan = flukeSpan * uEnv;
                const float uRamp = 0.24f + 0.76f * u;

                // Balanced broad whale heart-wing arch (plump beluga.png 0° silhouette + gentle -45°/-90° rear heart!)
                const float sweepBack = (1.5f + 0.5f * rearShow) * scEff * av2 * u;
                const float sideChordShift = sideCant * v * 5.8f * scEff * u;
                const float chordReach = flukeChord * (0.86f - 0.36f * rearShow);
                const float lx0 = belRootX - u * chordReach - sweepBack + sideChordShift;

                const float sideArchY = -0.27f - 0.36f * u - 0.04f * u * u;
                const float rearArchY = -0.24f - (0.30f + climbGuard) * u;
                const float archMix = sideArchY * (1.0f - rearShow) + rearArchY * rearShow;
                const float sideSpreadY = (-sideCant * 0.44f * v * uRamp - sideOnly * 0.08f * av2 * u) * by;
                // Gentle joyful butterfly cup at rear views lifts outer rounded petal tips subtly into classic whale heart-wings!
                const float rearCupY = -0.08f * rearShow * av2 * u * by;
                const float baseArchY = (archMix * (1.0f - 0.94f * belFrontDrop) + 0.18f * av2 * belFrontDrop) * by;
                const float ly0 = baseArchY + sideSpreadY + rearCupY + spineFlexY - beatY * (0.34f + 0.66f * u);
                const float lz0 = v * halfSpan + spineFlexZ;

                const float dPxDu = -chordReach - (1.5f + 0.5f * rearShow) * scEff * av2 + sideCant * v * 5.8f * scEff;
                const float dArchDu = (-0.36f - 0.08f * u) * (1.0f - rearShow) + (-(0.30f + climbGuard)) * rearShow;
                const float dPyDu = (dArchDu * (1.0f - 0.94f * belFrontDrop)) * by
                                  + (-sideCant * 0.44f * v * 0.76f - sideOnly * 0.08f * av2 - 0.08f * rearShow * av2) * by
                                  - beatY * 0.66f;
                const float dPzDu = v * flukeSpan * (0.60f * 2.02f * fastCos(clampf(u * 2.02f, 0.0f, 2.45f)));
                const float dPxDv = -(3.0f + 1.0f * rearShow) * scEff * v * u + sideCant * 5.8f * scEff * u;
                const float dPyDv = (-sideCant * 0.44f * uRamp - (sideOnly * 0.16f + rearShow * 0.16f) * v * u
                                   + 0.36f * v * belFrontDrop) * by;
                const float dPzDv = halfSpan;

                float lnx = dPyDu * dPzDv - dPzDu * dPyDv;
                float lny = dPzDu * dPxDv - dPxDu * dPzDv;
                float lnz = dPxDu * dPyDv - dPyDu * dPxDv;
                if (lny > 0.0f) { lnx = -lnx; lny = -lny; lnz = -lnz; }
                const float nL2 = lnx * lnx + lny * lny + lnz * lnz;
                if (nL2 > 1e-6f) { const float iL = invSqrtFast(nL2); lnx *= iL; lny *= iL; lnz *= iL; }
                else { lnx = -0.32f; lny = -0.94f; lnz = 0.0f; }

                const float petalV = fastSin(clampf(av * 2.55f, 0.0f, 3.1415926f));
                const float uLimV = std::max(0.46f, (0.60f + 0.40f * petalV) * (1.0f - 0.12f * av4));
                const float uRel = clampf(u / uLimV, 0.0f, 1.0f);
                // Generous soft pillowy 3D dome lift makes both lobes read thick & plush across ALL 360° (including +20°/+35°)!
                const float domeLift = (3.3f + 0.7f * absCyTail) * (1.0f - 0.72f * belFrontDrop) * scEff * (1.0f - 0.20f * u) * (1.0f - uRel * uRel * 0.45f) * (1.0f - av2 * 0.40f);

                const float lx = lx0 + lnx * domeLift;
                const float ly = ly0 + lny * domeLift;
                const float lz = lz0 + lnz * domeLift;

                // Bright sunlit upward-and-rearward normal blend so snowy fluke matches Beluga's creamy snow-white body!
                float bnx = lnx * 0.48f - 0.42f;
                float bny = lny * 0.60f - 0.48f;
                float bnz = lnz * 0.55f + v * 0.22f;
                const float bnL2 = bnx * bnx + bny * bny + bnz * bnz;
                if (bnL2 > 1e-6f) { const float iB = invSqrtFast(bnL2); bnx *= iB; bny *= iB; bnz *= iB; }

                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotBelTailPx(lx, ly, lz, wx, wy, wz);
                float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
                rotBelTailPx(bnx, bny, bnz, wnx, wny, wnz);
                const float wzN = wz * invRefR;
                const float persp = clampf(1.0f + wzN * 0.10f, 0.90f, 1.12f);
                const float smoothAo = clampf(0.02f - wzN * 0.04f, 0.0f, 0.07f) + (u < 0.16f ? (0.16f - u) * 0.30f : 0.0f);
                out = {float(cx) + wx * persp, float(drawY) + wy * persp, u, v, wnx, wny, wnz, smoothAo, wz};
                outWz = wz;
            };

            TriShaderParams belSh{};
            belSh.kind = TriShaderKind::BelugaFluke;
            belSh.colA = belugaTop;
            belSh.colB = belugaMid;
            belSh.colC = belugaBot;
            belSh.colD = belugaRim;
            belSh.flags = hdMesh ? 0u : 64u;

            QuadSortKey *const qKeys = vBuf.qKeys;
            int qCount = 0;
            for (int iu = 0; iu < NbU; ++iu) {
                const float uM = (float(iu) + 0.5f) / float(NbU);
                for (int iv = 0; iv < NbV - 1; ++iv) {
                    const float vM = -1.0f + 2.0f * (float(iv) + 0.5f) / float(NbV - 1);
                    TriVert3D tmp{}; float wzM = 0.0f;
                    evalBelugaVert(uM, vM, tmp, wzM);
                    qKeys[qCount++] = {uint8_t(iu), uint8_t(iv), wzM};
                }
            }
            for (int a = 1; a < qCount; ++a) {
                const QuadSortKey key = qKeys[a];
                int b = a - 1;
                while (b >= 0 && qKeys[b].z > key.z) { qKeys[b + 1] = qKeys[b]; --b; }
                qKeys[b + 1] = key;
            }
            for (int qi = 0; qi < qCount; ++qi) {
                const int iu = qKeys[qi].iu, iv = qKeys[qi].iv;
                const float u0 = float(iu) / float(NbU), u1 = float(iu + 1) / float(NbU);
                const float v0 = -1.0f + 2.0f * float(iv) / float(NbV - 1);
                const float v1 = -1.0f + 2.0f * float(iv + 1) / float(NbV - 1);
                TriVert3D q00{}, q10{}, q11{}, q01{}; float wzTmp = 0.0f;
                evalBelugaVert(u0, v0, q00, wzTmp);
                evalBelugaVert(u1, v0, q10, wzTmp);
                evalBelugaVert(u1, v1, q11, wzTmp);
                evalBelugaVert(u0, v1, q01, wzTmp);
                rasterTri3D(p, q00, q10, q11, scBody, belSh, &zBuf, true, 16);
                rasterTri3D(p, q00, q11, q01, scBody, belSh, &zBuf, true, 16);
            }
            return;
        }

        // 1C. Anti-Folding Smooth 3D S-Wave UV Tail (single back-to-front Z-buffered pass!)
        // Subtle organic resting S-curl prevents flat edge-on knife-slits down the back in -90 deg rear view!
        float spX[MaxNu + 1], spZ[MaxNu + 1], spTx[MaxNu + 1], spTz[MaxNu + 1], spPhi[MaxNu + 1];
        const float ds = (tailLen * 1.04f) / float(Nu);
        const float restCurlZ = (isGuppy ? 1.85f : (id == 2 ? 4.20f : (id == 19 ? 2.10f : (isPuffer(id) || id == 18 ? 1.40f : 0.90f)))) * scEff * (1.0f - 0.35f * napPose);
        for (int iu = 0; iu <= Nu; ++iu) {
            const float u = float(iu) / float(Nu);
            const float phi = phase * tailFreq - u * tailWaveK;
            spPhi[iu] = phi;
            const float wEnv = 0.14f + 0.86f * u * (0.60f + 0.40f * sqrtf(u));
            const float silkWave = isGuppy ? (fastSin(phi) + 0.30f * fastSin(phi * 2.0f + 0.8f)) : fastSin(phi);
            spZ[iu] = spineFlexZ * (1.0f + 0.25f * u) + ampZ * wEnv * silkWave
                    + restCurlZ * u * (0.35f + 0.65f * u)
                    + turnWhip * 3.6f * scEff * u * u + finDrag * 1.4f * scEff * u;
        }
        spX[0] = rootX;
        const float invDs2 = 1.0f / std::max(1e-4f, ds * ds);
        const float arcShrink = (isGuppy || isVeil) ? 0.16f : 0.36f;
        for (int iu = 1; iu <= Nu; ++iu) {
            const float dz = spZ[iu] - spZ[iu - 1];
            const float dx = -ds * invSqrtFast(1.0f + arcShrink * dz * dz * invDs2);
            spX[iu] = spX[iu - 1] + dx;
        }
        for (int iu = 0; iu <= Nu; ++iu) {
            const int i0 = std::max(0, iu - 1), i1 = std::min(Nu, iu + 1);
            float tx = spX[i1] - spX[i0], tz = spZ[i1] - spZ[i0];
            const float tL2 = tx * tx + tz * tz;
            if (tL2 > 1e-6f) { const float iL = invSqrtFast(tL2); spTx[iu] = tx * iL; spTz[iu] = tz * iL; }
            else { spTx[iu] = -1.0f; spTz[iu] = 0.0f; }
        }

        const float topTailPx = cache->tailTopPx[slot] * scEff * (inflatedPuffer ? 0.56f : 1.0f);
        const float botTailPx = cache->tailBotPx[slot] * scEff * (inflatedPuffer ? 0.56f : 1.0f);
        const float tailSpanY = topTailPx + botTailPx;
        const float twistAmp = (isGuppy ? 2.05f : (id == 2 ? 4.60f : (id == 19 ? 2.80f : (id == 0 ? 2.85f : (isPuffer(id) || id == 18 ? 1.15f : 0.85f))))) * scEff * effortMul;
        const float cupAmp   = (isGuppy ? 1.85f : (id == 2 ? 3.20f : (id == 19 ? 2.40f : (id == 0 ? 2.40f : (isPuffer(id) || id == 18 ? 1.25f : 0.95f))))) * scEff * effortMul;

        TriShaderParams tailSh{};
        tailSh.kind = TriShaderKind::TexFin;
        tailSh.tex = hdMesh ? cache->tail[slot] : cache->tailMip[slot];
        tailSh.texW = hdMesh ? TailW : TailMipW;
        tailSh.texH = hdMesh ? TailH : TailMipH;
        tailSh.rMap = rMap;
        tailSh.gMap = gMap;
        tailSh.bMap = bMap;
        tailSh.specMul = (isGuppy || isVeil) ? 1.05f : 0.78f;
        tailSh.sssBase = isGuppy ? 0.46f : ((id == 2 || id == 0) ? 0.42f : 0.30f);
        tailSh.sssSlope = 0.70f;
        tailSh.pleatGain = (scale >= 0.85f) ? 1.0f : 0.0f;
        tailSh.flags = (isSoftSilk ? 1u : 0u) | (hdMesh ? 0u : 32u);
        const unsigned baseTailOut = (id == 2 || id == 5 || id == 19) ? 8u
                                   : ((id == 0 || id == 7 || id == 8 || id == 11 || id == 18) ? 9u : 12u);
        const float edgeOnFade = clampf(fabsf(cyaw) * 1.65f + 0.38f, 0.38f, 1.0f);
        tailSh.maxOutlineA = static_cast<uint8_t>(std::max(5u, static_cast<unsigned>(float(baseTailOut) * edgeOnFade + 0.5f)));

        // Goldfish (#0): Plush twin-lobe V-spread 3D butterfly fantail (peeks adorably even at 90/270 deg!)
        const int nLobes = isGoldTwin ? 2 : 1;
        int lobeOrder[2] = {0, 1};
        if (isGoldTwin) {
            float wzL0 = 0.0f, wzL1 = 0.0f, txT = 0.0f, tyT = 0.0f;
            rotVecPx(spX[Nu], 0.0f, spZ[Nu] - 0.32f * tailLen, txT, tyT, wzL0);
            rotVecPx(spX[Nu], 0.0f, spZ[Nu] + 0.32f * tailLen, txT, tyT, wzL1);
            if (wzL0 > wzL1) std::swap(lobeOrder[0], lobeOrder[1]);
        }

        for (int li = 0; li < nLobes; ++li) {
            const float lobeSplay = isGoldTwin ? ((lobeOrder[li] == 0 ? -0.34f : 0.34f) * tailLen) : 0.0f;
            const float lobePhOff = (isGoldTwin && lobeOrder[li] == 1) ? 0.80f : 0.0f;
            const auto evalTailVert = [&](int iu, float vf, TriVert3D &out, float &outWz) {
                const float u = float(iu) / float(Nu);
                const float v = vf * 2.0f - 1.0f;
                const float phiL = spPhi[iu] + lobePhOff;
                const float tAng = phiL + v * 1.15f;
                const float sinT = fastSin(tAng), cosT = fastCos(tAng);
                const float sinP = fastSin(phiL), cosP = fastCos(phiL);
                const float twist3D = sinT * twistAmp * u;
                const float cup3D = cosP * cupAmp * (1.0f - v * v) * u;
                const float perpX = -spTz[iu];
                const float perpZ = spTx[iu];
                const float latOff = twist3D + cup3D + lobeSplay * u * (0.30f + 0.70f * u);

                const float lx = spX[iu] + perpX * latOff;
                const float silkVertY = isGuppy ? (fastSin(phiL * 1.15f) * 1.15f * scEff * u)
                                      : isGoldTwin ? (cosP * 0.45f * scEff * u + 1.40f * u * u * scEff)
                                      : (cosP * 0.35f * scEff * u);
                const float ly = -topTailPx + vf * tailSpanY + silkVertY + finDrag * 1.2f * scEff * u;
                const float lz = spZ[iu] + perpZ * latOff;

                const float dLatDu = (sinT - u * tailWaveK * cosT) * twistAmp
                                   + (cosP + u * tailWaveK * sinP) * cupAmp * (1.0f - v * v)
                                   + lobeSplay * (0.30f + 1.40f * u);
                const float dPxDu = spTx[iu] * tailLen + perpX * dLatDu;
                const float dPyDu = 0.0f;
                const float dPzDu = spTz[iu] * tailLen + perpZ * dLatDu;
                const float dLatDv = cosT * 1.15f * twistAmp * u - cosP * cupAmp * 2.0f * v * u;
                const float dPxDv = perpX * dLatDv;
                const float dPyDv = 0.5f * tailSpanY;
                const float dPzDv = perpZ * dLatDv;

                float lnx = dPyDu * dPzDv - dPzDu * dPyDv;
                float lny = dPzDu * dPxDv - dPxDu * dPzDv;
                float lnz = dPxDu * dPyDv - dPyDu * dPxDv;
                const float nL2 = lnx * lnx + lny * lny + lnz * lnz;
                if (nL2 > 1e-6f) { const float iL = invSqrtFast(nL2); lnx *= iL; lny *= iL; lnz *= iL; }
                else { lnx = 0.0f; lny = 0.0f; lnz = 1.0f; }

                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotVecPx(lx, ly, lz, wx, wy, wz);
                float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
                rotVecPx(lnx, lny, lnz, wnx, wny, wnz);
                const float wzN = wz * invRefR;
                const float persp = clampf(1.0f + wzN * 0.10f, 0.90f, 1.12f);
                const float smoothAo = clampf(0.08f - wzN * 0.08f, 0.0f, 0.20f) + (u < 0.30f ? (0.30f - u) * 1.20f : 0.0f);

                out.sx = float(cx) + wx * persp;
                out.sy = float(drawY) + wy * persp;
                out.u = u; out.v = vf;
                out.nx = wnx; out.ny = wny; out.nz = wnz;
                out.ao = smoothAo;
                out.wz = wz;
                outWz = wz;
            };

            int stripIds[MaxNu];
            float stripZ[MaxNu];
            for (int iu = 0; iu < Nu; ++iu) {
                const float uM = (float(iu) + 0.5f) / float(Nu);
                const float xm = 0.5f * (spX[iu] + spX[iu + 1]);
                const float zm = 0.5f * (spZ[iu] + spZ[iu + 1]) + lobeSplay * uM;
                float wxM = 0.0f, wyM = 0.0f, wzMid = 0.0f;
                rotVecPx(xm, 0.0f, zm, wxM, wyM, wzMid);
                stripIds[iu] = iu;
                stripZ[iu] = wzMid;
            }
            for (int a = 1; a < Nu; ++a) {
                const int key = stripIds[a];
                const float kz = stripZ[a];
                int b = a - 1;
                while (b >= 0 && stripZ[b] > kz) {
                    stripIds[b + 1] = stripIds[b];
                    stripZ[b + 1] = stripZ[b];
                    --b;
                }
                stripIds[b + 1] = key;
                stripZ[b + 1] = kz;
            }

            // Precompute all (Nu+1) x Nv tail vertices ONCE into off-stack PSRAM tailGrid (2x fewer trig/rot/norm evals!)
            for (int iu = 0; iu <= Nu; ++iu) {
                for (int iv = 0; iv < Nv; ++iv) {
                    const float vf = float(iv) / float(Nv - 1);
                    float wzTmp = 0.0f;
                    evalTailVert(iu, vf, vBuf.tailGrid[iu][iv], wzTmp);
                }
            }
            for (int si = 0; si < Nu; ++si) {
                const int iu = stripIds[si];
                const TriVert3D *const c0 = vBuf.tailGrid[iu];
                const TriVert3D *const c1 = vBuf.tailGrid[iu + 1];
                for (int iv = 0; iv < Nv - 1; ++iv) {
                    rasterTri3D(p, c0[iv], c1[iv], c1[iv + 1], scBody, tailSh, &zBuf, true, 16);
                    rasterTri3D(p, c0[iv], c1[iv + 1], c0[iv + 1], scBody, tailSh, &zBuf, true, 16);
                }
            }
        }
    };

    drawSculptedTail3D();
    }
    if (subNowUs) { const uint32_t t = subNowUs(); gDrawProf->subTailUs = t - subT0; subT0 = t; }
    {
    // ===============================================================================================
    // Single-Pass Z-Buffered 3D Centerline Dorsal & Anal Fin Ribbons (with Activated FrontFinKind!)
    // - LionSpikes (#11): 2-layer V-splayed radiating 3D zebra mane (dramatic at ALL 360 deg!)
    // - TallAngel (#8): Soaring swept-back crescent sails extending past uBody0!
    // - Betta (#2): Wide ruffled billowing Z-wave veils framing both shoulders in front view!
    // ===============================================================================================
    const auto drawCenterlineFin3D = [&](bool isDorsal) __attribute__((noinline)) {
        if (inflatedPuffer) return;
        if (!isDorsal && (isBaby || scale < 0.65f)) return; // Skip 1px ventral micro-fin on tiny baby fish!
        const bool present = isDorsal ? cache->hasDorsal[slot] : cache->hasAnal[slot];
        if (!present) return;
        const bool isLion = (fs.finKind == FrontFinKind::LionSpikes);
        const float lionFlare = (isLion && reaction > 0.12f) ? (1.0f + 0.18f * clampf(reaction, 0.0f, 1.0f)) : 1.0f;
        const float napRelax = isLion ? lionFlare : (isDorsal ? (1.0f - 0.24f * napPose) : (1.0f - 0.12f * napPose));
        const float finHPx = (isDorsal ? cache->dorsHPx[slot] : cache->analHPx[slot]) * scEff * napRelax;
        if (finHPx < 1.5f) return;
        const bool hdFin = hdMode;
        const uint32_t *const finTex = hdFin
            ? (isDorsal ? cache->dorsal[slot] : cache->anal[slot])
            : (isDorsal ? cache->dorsalMip[slot] : cache->analMip[slot]);
        const float dirY = isDorsal ? -1.0f : 1.0f;
        const bool isAngel = (fs.finKind == FrontFinKind::TallAngel);
        const bool isBetta = (id == 2);
        const bool isGourami = (id == 4);
        const bool isDiscus = (id == 9);
        const bool isSoftSilk = (fs.finKind == FrontFinKind::VeilSilk || fs.finKind == FrontFinKind::GuppyMosaic ||
                                 isAngel || isLion);

        const bool farMidFin = (!hdFin && !isLion && lit != nullptr && lit->depthZ < 0.62f);
        const int Nf = (isBaby || scale < 0.65f) ? 2
                     : (hdFin ? ((isLion && !isDorsal) ? 4 : 5) : (farMidFin ? 3 : 4));
        TriVert3D *const baseV = cache->meshScratch.cols[0];
        TriVert3D *const tipV  = cache->meshScratch.cols[1];
        const float swayAmp = (isBetta ? 3.6f : (isSoftSilk ? 2.4f : 1.6f)) * scEff * (1.0f - 0.55f * napPose);

        TriShaderParams finSh{};
        finSh.kind = TriShaderKind::TexFin;
        finSh.tex = finTex;
        finSh.texW = hdFin ? FinW : FinMipW;
        finSh.texH = hdFin ? FinH : FinMipH;
        finSh.rMap = rMap;
        finSh.gMap = gMap;
        finSh.bMap = bMap;
        finSh.specMul = isSoftSilk ? 0.95f : 0.72f;
        finSh.sssBase = isBetta ? 0.44f : 0.28f;
        finSh.sssSlope = 0.70f;
        finSh.pleatGain = (hdFin || scale >= 0.92f) ? 1.0f : 0.0f;
        finSh.flags = (isSoftSilk ? 1u : 0u) | 4u | (hdFin ? 0u : 32u); // bit2=V-SSS, bit5=fastLiveTex
        finSh.maxOutlineA = (isBetta || id == 5 || id == 18 || id == 19) ? 8u
                          : ((id == 7 || isAngel || isLion) ? 9u : 11u);

        // Lionfish (#11): 2-layer radial sunburst starting right at 12-o'clock crest (ZERO top V-notch gap at 90/-90 deg!)
        // Betta (#2): Single graceful undulating S-wave baroque silk curtain (ZERO bunny-ear split at 90/-90 deg!)
        const int nLayers = (isLion && !isBaby) ? 2 : 1;
        int lOrder[2] = {-1, 1};
        if (nLayers == 2) {
            float lz0 = 0.0f, lz1 = 0.0f, txT = 0.0f, tyT = 0.0f;
            rotVecPx(0.0f, dirY * (by + finHPx * 0.6f), -0.55f * finHPx, txT, tyT, lz0);
            rotVecPx(0.0f, dirY * (by + finHPx * 0.6f),  0.55f * finHPx, txT, tyT, lz1);
            if (lz0 > lz1) std::swap(lOrder[0], lOrder[1]);
        }

        for (int li = 0; li < nLayers; ++li) {
            const float lSgn = float(lOrder[li]);
            const float layerPhase = (nLayers == 2) ? (lSgn * 0.55f) : 0.0f;
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotVecPx(isLion ? 0.32f : 0.0f, dirY * 0.24f, (nLayers == 2) ? (lSgn * 0.90f) : 0.97f, wnx, wny, wnz);

            float segWz[4];
            int segOrd[4] = {0, 1, 2, 3};
            for (int i = 0; i < Nf; ++i) {
                const float uf = float(i) / float(Nf - 1);
                // Angelfish & Gourami bridge smoothly; Betta anchors cleanly on torso leaving open aqua water gaps before tail!
                const float lx = isAngel ? (-1.08f + uf * 1.92f)
                               : isBetta ? ((isDorsal ? -0.82f : -0.84f) + uf * 1.62f)
                               : isGourami ? (-1.04f + uf * 1.88f)
                               : (uf * 2.0f - 1.0f);
                const float lxClamped = clampf(lx, -0.95f, 0.95f);
                const float arch = sqrtf(std::max(0.08f, 1.0f - lxClamped * lxClamped * (isDiscus ? 0.96f : 0.90f)));
                const float baseLx = lxClamped * ax;
                const float flexC = (lxClamped < 0.0f) ? (lxClamped * lxClamped) : 0.0f;
                const float archBase = (id == 18) ? 0.96f : (isGourami ? 0.80f : (isDiscus ? 0.92f : 0.88f));
                const float baseLy = dirY * (by * ((id == 18) ? 0.96f : (arch * archBase))) + spineFlexY * flexC;
                const float napSweep = isLion ? 0.0f : (0.22f * ax * napPose * (1.0f - uf));
                const float sweepBack = (isAngel ? (0.58f * ax * (1.0f - uf))
                                       : isBetta ? (0.36f * ax * (1.0f - uf))
                                       : (id == 5) ? (0.44f * ax * (1.0f - uf))
                                       : (((isDorsal ? 0.5f : 0.4f) + fabsf(finDrag) * 1.1f) * scEff * (1.0f - uf))) + napSweep;
                const float tipLx = lx * ax - sweepBack;
                // Lionfish radial starburst fan: closes 12-o'clock crest (uf=0 at Z≈0) and sweeps smoothly out to wide halo!
                const float lionFanY = isLion ? (1.02f - 0.54f * uf * uf) : 1.0f;
                const float lionFanZ = isLion ? (lSgn * finHPx * (0.04f + 0.80f * uf * (0.55f + 0.45f * uf))) : 0.0f;
                // Betta phase-proof flowing C-billow silk ribbon (ZERO 90/-90 deg thin vertical stick, ZERO bunny ears!)
                const float bettaFlareZ = isBetta
                    ? (((isDorsal ? 1.0f : -1.0f) * (4.6f * (0.42f + 0.58f * (1.0f - uf))) + fastSin(uf * 4.2f + phase * 1.3f + (isDorsal ? 0.0f : 2.2f)) * 2.5f) * scEff)
                    : 0.0f;
                // Angelfish delicate flowing tip ribbon sway (keeps edge-on 90/-90 deg sails crisp & continuous!)
                const float angelWaveZ = isAngel ? ((isDorsal ? 1.0f : -1.0f) * 1.35f * scEff * (1.0f - uf)) : 0.0f;
                const float tipLy = dirY * (by * ((id == 18) ? 0.96f : (arch * archBase)) + finHPx * (isAngel ? (1.02f - 0.14f * uf) : lionFanY)) + spineFlexY * flexC;
                const float tipLz = lionFanZ + bettaFlareZ + angelWaveZ + spineFlexZ * flexC
                                  + fastSin(phase * 1.85f - uf * 2.6f + (isDorsal ? 0.0f : 1.4f) + layerPhase) * swayAmp
                                  + turnWhip * 1.2f * scEff * (1.0f - uf);

                float bwx = 0.0f, bwy = 0.0f, bwz = 0.0f;
                const float baseLz = isLion ? (lSgn * (0.04f + 0.28f * uf) * cz) : 0.0f;
                rotVecPx(baseLx, baseLy, baseLz + spineFlexZ * flexC, bwx, bwy, bwz);
                float twx = 0.0f, twy = 0.0f, twz = 0.0f;
                rotVecPx(tipLx, tipLy, tipLz, twx, twy, twz);

                const float bWzN = bwz * invRefR, tWzN = twz * invRefR;
                const float pB = clampf(1.0f + bWzN * 0.10f, 0.90f, 1.12f);
                const float pT = clampf(1.0f + tWzN * 0.10f, 0.90f, 1.12f);
                const float aoB = clampf(0.32f - bWzN * 0.08f, 0.14f, 0.44f);
                const float aoT = clampf(0.04f - tWzN * 0.08f, 0.0f, 0.14f);

                baseV[i] = {float(cx) + bwx * pB, float(drawY) + bwy * pB, uf, 0.0f, wnx, wny, wnz, aoB, bwz};
                tipV[i]  = {float(cx) + twx * pT, float(drawY) + twy * pT, uf, 1.0f, wnx, wny, wnz, aoT, twz};
            }
            const float finUMin = isDorsal ? cache->dorsUMin[slot] : cache->analUMin[slot];
            const float finUMax = isDorsal ? cache->dorsUMax[slot] : cache->analUMax[slot];
            for (int i = 0; i < Nf - 1; ++i) segWz[i] = 0.25f * (baseV[i].wz + baseV[i + 1].wz + tipV[i].wz + tipV[i + 1].wz);
            for (int a = 1; a < Nf - 1; ++a) {
                const int key = segOrd[a];
                const float kz = segWz[key];
                int b = a - 1;
                while (b >= 0 && segWz[segOrd[b]] > kz) { segOrd[b + 1] = segOrd[b]; --b; }
                segOrd[b + 1] = key;
            }
            for (int oi = 0; oi < Nf - 1; ++oi) {
                const int i = segOrd[oi];
                // Skip 100%-transparent outer fin segments (zero visual change, saves 25-50% of dorsal/anal tris!)
                if (baseV[i + 1].u < finUMin || baseV[i].u > finUMax) continue;
                rasterTri3D(p, baseV[i], baseV[i + 1], tipV[i + 1], scBody, finSh, &zBuf, true, 0);
                rasterTri3D(p, baseV[i], tipV[i + 1], tipV[i], scBody, finSh, &zBuf, true, 0);
            }
        }
    };

    drawCenterlineFin3D(true);
    drawCenterlineFin3D(false);
    }
    if (subNowUs) { const uint32_t t = subNowUs(); gDrawProf->subDfinUs = t - subT0; subT0 = t; }
    {
    // ===============================================================================================
    // Single-Pass Z-Buffered 3D Pectoral Fan Blades, Gourami/Angelfish Feelers & Lionfish Fan Plumes!
    // ===============================================================================================
    const auto drawPectoralsAndFeelers = [&]() __attribute__((noinline)) {
        // #4 Pearl Gourami & #8 Angelfish: Graceful dark-outlined curving 3D twin ventral feeler ribbons!
        if ((id == 4 || id == 8) && !inflatedPuffer && !isBaby) {
            uint16_t fInk = (id == 4) ? applyTint(f3Rgb(118, 86, 122), rMap, gMap, bMap)
                                      : applyTint(f3Rgb(62, 86, 118), rMap, gMap, bMap);
            uint16_t fCore = (id == 8) ? applyTint(f3Rgb(176, 232, 232), rMap, gMap, bMap)
                                       : applyTint(f3Rgb(255, 240, 222), rMap, gMap, bMap);
            if (fogA16 > 0u) { blendPixel(fInk, fogCol, fogA16); blendPixel(fCore, fogCol, fogA16); }
            const int nSteps = (id == 8) ? 16 : 16;
            for (int side = -1; side <= 1; side += 2) {
                const float sgn = float(side);
                const float sway = fastSin(phase * 2.1f + sgn * 1.1f) * 0.18f;
                float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
                float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
                float txW = 0.0f, tyW = 0.0f, tzW = 0.0f;
                if (id == 8) {
                    // Long gracefully backward-swept Angelfish pelvic silk ribbons (NEVER stiff stick-figure legs at 90 deg!)
                    rotBodyPx(0.22f, 0.84f, sgn * 0.18f, bxW, byW, bzW);
                    rotBodyPx(-0.44f, 1.38f + sway * 0.5f, sgn * 0.34f, mxW, myW, mzW);
                    rotBodyPx(-1.32f, 1.72f + sway, sgn * 0.48f, txW, tyW, tzW);
                } else {
                    // Graceful Pearl Gourami filamentous pearl-cream feelers (reach playfully forward when exploring/probing!)
                    const float probe = clampf(reaction, 0.0f, 1.0f);
                    rotBodyPx(0.32f, 0.82f, sgn * 0.22f, bxW, byW, bzW);
                    rotBodyPx(-0.34f + probe * 0.62f, 1.38f - probe * 0.18f + sway * 0.50f, sgn * (0.38f + probe * 0.12f), mxW, myW, mzW);
                    rotBodyPx(-1.18f + probe * 1.72f, 1.64f - probe * 0.42f + sway * 0.90f, sgn * (0.48f + probe * 0.16f), txW, tyW, tzW);
                }
                for (int k = 1; k <= nSteps; ++k) {
                    const float t = float(k) / float(nSteps);
                    const float omt = 1.0f - t;
                    const float wx = omt * omt * bxW + 2.0f * omt * t * mxW + t * t * txW;
                    const float wy = omt * omt * byW + 2.0f * omt * t * myW + t * t * tyW;
                    const float wz = omt * omt * bzW + 2.0f * omt * t * mzW + t * t * tzW;
                    const int px = cx + int(wx + 0.5f);
                    const int py = drawY + int(wy + 0.5f);
                    const int16_t fzQ = static_cast<int16_t>(clampf(wz * 64.0f, -31000.0f, 31000.0f));
                    const unsigned aCore = static_cast<unsigned>(clampf(15.0f - t * 4.5f, 8.0f, 15.0f));
                    const unsigned aInk = static_cast<unsigned>(clampf(12.0f - t * 4.0f, 6.0f, 12.0f));
                    if (px >= 1 && px < W - 1 && py >= 28 && py < H - 1 && zBuf.test(px, py, fzQ, 48)) {
                        blendPixel(p[(py + 1) * W + px], fInk, aInk);
                        if (t < 0.72f) blendPixel(p[py * W + (px - 1)], fInk, (aInk * 3u) >> 2);
                        blendPixel(p[py * W + px], fCore, aCore);
                    }
                }
            }
        }
        int sides[2] = {-1, 1};
        float sideZ[2] = {0.0f, 0.0f};
        for (int sIdx = 0; sIdx < 2; ++sIdx) {
            float txW = 0.0f, tyW = 0.0f;
            rotVecPx(0.0f, 0.30f * by, float(sides[sIdx]) * 1.15f * cz, txW, tyW, sideZ[sIdx]);
        }
        if (sideZ[0] > sideZ[1]) std::swap(sides[0], sides[1]);

        for (int sIdx = 0; sIdx < 2; ++sIdx) {
            if (isBaby && sideZ[sIdx] < -0.5f) continue; // Skip rear-occluded sub-pixel pectoral on tiny baby fish!
            const int side = sides[sIdx];
            const float sgn = float(side);
            const bool isBelugaPec = (id == 20);
            const bool isLionPec = (id == 11);
            const float pFreq = ((id == 18 || isPuffer(id)) ? 5.8f : (isBelugaPec ? 2.1f : (isLionPec ? 1.8f : 3.0f))) * (0.85f + 0.35f * swimEffort);
            const float flapAmp = 1.0f - 0.72f * napPose;
            const float napTuck = 1.0f - 0.18f * napPose;
            const float flap = isBelugaPec ? (belKin.pecWave * 0.65f) : (fastSin(phase * pFreq + (side < 0 ? 1.5f : 0.0f)) * flapAmp);
            const float rowSwing = isBelugaPec ? (belKin.pecWave * 0.55f) : (fastCos(phase * pFreq + (side < 0 ? 1.5f : 0.0f)) * flapAmp);
            const float baseX = isLionPec ? (0.18f * ax) : (isBelugaPec ? (0.08f * ax) : (0.14f * ax));
            const float baseY = isBelugaPec ? (0.50f * by) : (isLionPec ? (0.18f * by) : (0.28f * by));
            const float baseZ = sgn * (isBelugaPec ? 0.62f : 0.86f) * cz;
            const float lionPecFlare = (isLionPec && reaction > 0.12f) ? (1.0f + 0.22f * clampf(reaction, 0.0f, 1.0f)) : 1.0f;
            const float pLen = fs.pecLen * scEff * (inflatedPuffer ? 0.72f : lionPecFlare);
            const float pWid = fs.pecH * scEff * (inflatedPuffer ? 0.72f : (1.0f + (lionPecFlare - 1.0f) * 0.65f));
            // Beluga flippers tuck gracefully downward & swept back along the baby-blue belly like beluga.png (ZERO snowman stick-arms!)
            const float tipX = isBelugaPec ? (baseX - pLen * (0.56f - 0.10f * rowSwing))
                             : isLionPec   ? (baseX - pLen * (0.72f - 0.18f * (lionPecFlare - 1.0f) * 4.0f - 0.10f * rowSwing))
                             : (baseX - pLen * (0.58f - 0.16f * rowSwing));
            const float tipY = isBelugaPec ? (baseY + pLen * (0.64f + 0.09f * flap + 0.12f * napPose))
                             : isLionPec   ? (baseY + pLen * (0.58f + 0.12f * flap + 0.16f * napPose))
                             : (baseY + pLen * (0.44f + 0.20f * flap + 0.26f * napPose));
            const float tipZ = isBelugaPec ? (baseZ + sgn * pLen * (0.46f + 0.08f * rowSwing) * napTuck)
                             : isLionPec   ? (baseZ + sgn * pLen * (0.76f + 0.10f * rowSwing) * napTuck)
                             : (baseZ + sgn * pLen * (0.68f + 0.12f * rowSwing) * napTuck);

            if (isBelugaPec || isLionPec) {
                const float midX = baseX + (tipX - baseX) * 0.54f;
                const float midY = baseY + (tipY - baseY) * 0.52f;
                const float midZ = baseZ + (tipZ - baseZ) * 0.58f;
                const float tipCapX = baseX + (tipX - baseX) * 0.98f;
                const float tipCapY = baseY + (tipY - baseY) * 0.98f;
                const float tipCapZ = baseZ + (tipZ - baseZ) * 0.98f;
                const float belZChord = isBelugaPec ? (-sgn * 0.36f * pWid) : 0.0f;
                const float bLoc[6][3] = {
                    {baseX + (isLionPec ? 0.30f : 0.64f) * pWid, baseY - (isLionPec ? 0.42f : 0.16f) * pWid, baseZ + belZChord * 0.65f},
                    {baseX - (isLionPec ? 0.30f : 0.64f) * pWid, baseY + (isLionPec ? 0.42f : 0.16f) * pWid, baseZ - belZChord * 0.65f},
                    {midX  + (isLionPec ? 0.36f : 1.18f) * pWid, midY  - (isLionPec ? 0.92f : 0.26f) * pWid, midZ  + belZChord},
                    {midX  - (isLionPec ? 0.36f : 1.18f) * pWid, midY  + (isLionPec ? 0.92f : 0.26f) * pWid, midZ  - belZChord},
                    {tipCapX + (isLionPec ? 0.32f : 0.78f) * pWid, tipCapY - (isLionPec ? 0.84f : 0.18f) * pWid, tipCapZ + belZChord * 0.72f},
                    {tipCapX - (isLionPec ? 0.32f : 0.78f) * pWid, tipCapY + (isLionPec ? 0.84f : 0.18f) * pWid, tipCapZ - belZChord * 0.72f},
                };
                const float bUV[6][2] = {{0.0f, 1.0f}, {0.0f, -1.0f}, {0.55f, 1.0f}, {0.55f, -1.0f}, {1.0f, 1.0f}, {1.0f, -1.0f}};
                TriVert3D *const bv = cache->meshScratch.cols[0];
                float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
                rotVecPx(0.10f, isLionPec ? -0.42f : -0.52f, sgn * (isLionPec ? 0.90f : 0.84f), wnx, wny, wnz);
                for (int k = 0; k < 6; ++k) {
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    rotVecPx(bLoc[k][0], bLoc[k][1], bLoc[k][2], wx, wy, wz);
                    const float wzN = wz * invRefR;
                    const float persp = clampf(1.0f + wzN * 0.10f, 0.90f, 1.12f);
                    const float smoothAo = clampf(0.08f - wzN * 0.08f, 0.0f, 0.20f) + (1.0f - bUV[k][0]) * (isBelugaPec ? 0.18f : 0.26f);
                    bv[k] = {float(cx) + wx * persp, float(drawY) + wy * persp, bUV[k][0], bUV[k][1], wnx, wny, wnz, smoothAo, wz};
                }
                TriShaderParams pecFanSh{};
                pecFanSh.kind = TriShaderKind::Pectoral;
                pecFanSh.colA = finColA;
                pecFanSh.colB = finColB;
                pecFanSh.colC = isLionPec
                    ? applyTint(f3Rgb(252, 178, 152), rMap, gMap, bMap)
                    : applyTint(f3Rgb(88, 122, 158), rMap, gMap, bMap);
                pecFanSh.flags = (isLionPec ? 32u : 2u) | (hdMode ? 0u : 64u); // Bit5=Lionfish fan, Bit1=Beluga paddle, Bit6=fastLiveIRAM
                rasterTri3D(p, bv[0], bv[1], bv[3], scBody, pecFanSh, &zBuf, true, 48);
                rasterTri3D(p, bv[0], bv[3], bv[2], scBody, pecFanSh, &zBuf, true, 48);
                rasterTri3D(p, bv[2], bv[3], bv[5], scBody, pecFanSh, &zBuf, true, 48);
                rasterTri3D(p, bv[2], bv[5], bv[4], scBody, pecFanSh, &zBuf, true, 48);
                // Baby Beluga (#20) second cambered 3D cross-thickness pillow shell: plump rounded mittens at 90°/-90° (ZERO thin pins!)
                if (isBelugaPec) {
                    const float tWid = 0.62f * pWid;
                    const float cLoc[6][3] = {
                        {baseX + 0.14f * tWid, baseY - 0.42f * tWid, baseZ + sgn * 0.56f * tWid},
                        {baseX - 0.14f * tWid, baseY + 0.42f * tWid, baseZ - sgn * 0.56f * tWid},
                        {midX  + 0.22f * tWid, midY  - 0.74f * tWid, midZ  + sgn * 0.96f * tWid},
                        {midX  - 0.22f * tWid, midY  + 0.74f * tWid, midZ  - sgn * 0.96f * tWid},
                        {tipCapX + 0.14f * tWid, tipCapY - 0.46f * tWid, tipCapZ + sgn * 0.64f * tWid},
                        {tipCapX - 0.14f * tWid, tipCapY + 0.46f * tWid, tipCapZ - sgn * 0.64f * tWid},
                    };
                    float cnx = 0.0f, cny = 0.0f, cnz = 0.0f;
                    rotVecPx(0.84f, -0.36f, sgn * 0.40f, cnx, cny, cnz);
                    for (int k = 0; k < 6; ++k) {
                        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                        rotVecPx(cLoc[k][0], cLoc[k][1], cLoc[k][2], wx, wy, wz);
                        const float wzN = wz * invRefR;
                        const float persp = clampf(1.0f + wzN * 0.10f, 0.90f, 1.12f);
                        const float smoothAo = clampf(0.08f - wzN * 0.08f, 0.0f, 0.20f) + (1.0f - bUV[k][0]) * 0.18f;
                        bv[k] = {float(cx) + wx * persp, float(drawY) + wy * persp, bUV[k][0], bUV[k][1], cnx, cny, cnz, smoothAo, wz};
                    }
                    rasterTri3D(p, bv[0], bv[1], bv[3], scBody, pecFanSh, &zBuf, true, 48);
                    rasterTri3D(p, bv[0], bv[3], bv[2], scBody, pecFanSh, &zBuf, true, 48);
                    rasterTri3D(p, bv[2], bv[3], bv[5], scBody, pecFanSh, &zBuf, true, 48);
                    rasterTri3D(p, bv[2], bv[5], bv[4], scBody, pecFanSh, &zBuf, true, 48);
                }
                continue;
            }

            const float pLoc[4][3] = {
                {baseX, baseY, baseZ},
                {baseX + (tipX - baseX) * 0.55f + 0.25f * pWid,
                 baseY + (tipY - baseY) * 0.42f - 0.85f * pWid,
                 baseZ + (tipZ - baseZ) * 0.58f},
                {tipX, tipY, tipZ},
                {baseX + (tipX - baseX) * 0.58f - 0.25f * pWid,
                 baseY + (tipY - baseY) * 0.62f + 0.95f * pWid,
                 baseZ + (tipZ - baseZ) * 0.52f},
            };
            const float pUV[4][2] = {{0.0f, 0.0f}, {0.55f, 1.0f}, {1.0f, 0.0f}, {0.55f, -1.0f}};
            TriVert3D *const pv = cache->meshScratch.cols[0];
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotVecPx(0.18f, -0.74f, sgn * 0.64f, wnx, wny, wnz);
            for (int k = 0; k < 4; ++k) {
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotVecPx(pLoc[k][0], pLoc[k][1], pLoc[k][2], wx, wy, wz);
                const float wzN = wz * invRefR;
                const float persp = clampf(1.0f + wzN * 0.10f, 0.90f, 1.12f);
                const float smoothAo = clampf(0.10f - wzN * 0.10f, 0.0f, 0.22f) + (1.0f - pUV[k][0]) * 0.26f;
                pv[k] = {float(cx) + wx * persp, float(drawY) + wy * persp,
                         pUV[k][0], pUV[k][1], wnx, wny, wnz, smoothAo, wz};
            }
            const bool silkPec = (fs.finKind == FrontFinKind::VeilSilk || fs.finKind == FrontFinKind::GuppyMosaic || id == 8 || id == 7);
            TriShaderParams pecSh{};
            pecSh.kind = TriShaderKind::Pectoral;
            pecSh.colA = finColA;
            pecSh.colB = finColB;
            pecSh.flags = (silkPec ? 1u : 0u) | ((id == 3 || id == 1) ? 8u : 0u);
            rasterTri3D(p, pv[0], pv[1], pv[2], scBody, pecSh, &zBuf, false, 32);
            rasterTri3D(p, pv[0], pv[2], pv[3], scBody, pecSh, &zBuf, false, 32);
        }
    };

    drawPectoralsAndFeelers();
    }
    if (subNowUs) { const uint32_t t = subNowUs(); gDrawProf->subPecUs = t - subT0; }
    if (inflatedPuffer) {
        drawPufferSpines3D(p, cx, drawY, ax, by, cz, puffAmt, yawRad, pitchRad, rollRad, rMap, gMap, bMap, scBody, &zBuf, hdMode);
    } else if (id == 13) {
        drawCoralRestingNubs3D(p, cx, drawY, ax, by, cz, scEff, yawRad, pitchRad, rollRad, rMap, gMap, bMap, scBody, &zBuf);
    }

    // Pass 5: Exact Per-Species 3D Forehead Hat Anchor (from FrontSpec, seated snugly on inflated Puffer dome!) + Depth-Occlusion Flag!
    if (outHatX || outHatY || outHatBehind) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        rotBodyPx(inflatedPuffer ? 0.16f : fs.hatLx, inflatedPuffer ? -0.90f : fs.hatLy, 0.0f, hxW, hyW, hzW);
        if (outHatX) *outHatX = cx + int(hxW);
        if (outHatY) *outHatY = std::max(9, drawY + int(hyW) - 1);
        if (outHatBehind) *outHatBehind = (hzW < -0.18f * cz) || (syaw < -0.60f && hzW < 0.0f);
    }
    return true;
}

// ===================================================================================================
// v35.2 UNIFIED 0..360-DEGREE TRUE TRI-AXIAL 3D BABY SEA TURTLE ENGINE + MICRO Z-BUFFER!
// Single-pass per-pixel Z-buffered Carapace, Neck, Head, Wings & Hind Paddles -> ZERO occlusion pops!
// ===================================================================================================
__attribute__((noinline))
static bool drawSeaTurtle3D(uint16_t *p, int cx, int cy, float scale,
                            float yawRad, float pitchRad, float rollRad,
                            float phase, float breathePhase, float hop, bool tucked, float reaction,
                            EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush, bool glassPeek,
                            const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                            const FishLighting *lit,
                            int *outHatX = nullptr, int *outHatY = nullptr,
                            float napPose = 0.0f,
                            float eatOpen = 0.0f, float chewRem = 0.0f,
                            bool *outHatBehind = nullptr, bool isBaby = false) {
    if (!p) return false;
    ensureTurtleShell();
    BodySkinCache *cache = getSkinCache();
    if (!cache) return false;

    const bool litOn = (lit != nullptr && lit->enabled);
    const float nightAmt = litOn ? lit->nightAmt : 0.0f;
    const float depthZ = litOn ? lit->depthZ : 0.76f;
    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.76f - depthZ) * 10.5f, 0.0f, 7.0f)) : 0u;
    const uint16_t fogCol = litOn ? lit->fogCol : f3Rgb(122, 184, 206);

    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const TurtleFlightKinematics tk = computeTurtleFlightKinematics(phase, tucked, napPose);
    const float tuckScale = tucked ? 0.92f : 1.0f;
    const float breathW = fastSin(breathePhase) * 0.016f * (1.0f + 0.45f * clampf(napPose, 0.0f, 1.0f));
    const float hopLift = hop > 0.01f ? fastSin(hop * 3.1415926f) : 0.0f;
    const float glideBob = -tk.bodyLift * 2.2f * scale;
    const int drawY = cy - int(hopLift * 12.0f) + int(glideBob);

    const float ax = std::min(28.0f, std::max(6.5f, 15.4f * scale * tuckScale));
    const float by = std::min(23.0f, std::max(5.0f, 11.0f * scale * tuckScale * (1.0f + breathW)));
    const float cz = std::min(24.0f, std::max(6.0f, 12.2f * scale * tuckScale));
    const float rx = sqrtf(ax * ax * cyaw * cyaw + cz * cz * syaw * syaw);
    const float ry = by;
    const float invRx = 1.0f / std::max(1.0f, rx);
    const float invRy = 1.0f / std::max(1.0f, ry);
    const float ca = (ax * cyaw) * invRx;
    const float sa = (cz * syaw) * invRx;
    const float zMulNx = ((ax * ax - cz * cz) * cyaw * syaw) * invRx;
    const float zMulNz = (ax * cz) * invRx;
    const float wingScale = 13.2f * scale * tuckScale;

    const float screenTilt = rollRad - pitchRad * cyaw;
    const bool hasTilt = (fabsf(screenTilt) > 0.015f);
    const float cTilt = hasTilt ? fastCos(screenTilt) : 1.0f;
    const float sTilt = hasTilt ? fastSin(screenTilt) : 0.0f;

    MicroZBuf zBuf{};
    {
        const float zReachX = rx + wingScale * 1.52f;
        const float zReachY = ry + wingScale * 1.42f;
        zBuf.init(activeZBufPtr(cache), cx, drawY,
                  fastCeilI(zReachX * fabsf(cTilt) + zReachY * fabsf(sTilt)) + 8,
                  fastCeilI(zReachX * fabsf(sTilt) + zReachY * fabsf(cTilt)) + 8);
    }

    const auto rotShellPx = [&](float lx, float ly, float lz, float &wxPx, float &wyPx, float &wzPx) {
        const float bx = lx * ax, by0 = ly * by, bz = lz * cz;
        const float px = bx * cpitch + by0 * spitch;
        const float py = -bx * spitch + by0 * cpitch;
        const float yx = px * cyaw - bz * syaw;
        const float yz = px * syaw + bz * cyaw;
        wxPx = yx * croll - py * sroll;
        wyPx = yx * sroll + py * croll;
        wzPx = yz;
    };
    const auto rotUnit = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
        const float px = lx * cpitch + ly * spitch;
        const float py = -lx * spitch + ly * cpitch;
        const float yx = px * cyaw - lz * syaw;
        const float yz = px * syaw + lz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };

    const auto shadeC = [&](uint16_t rawCol) -> uint16_t {
        uint16_t c = applyTint(rawCol, rMap, gMap, bMap);
        if (fogA16 > 0u) blendPixel(c, fogCol, fogA16);
        return c;
    };

    const Shade3DCtx scTurtle = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(44, 62, 74), 0.52f);
    const uint16_t inkCol     = shadeC(f3Rgb(44, 62, 74));
    const uint16_t inkTopCol  = shadeC(nightAmt > 0.45f ? f3Rgb(68, 96, 134) : f3Rgb(56, 74, 104));
    const uint16_t skinMint   = shadeC(f3Rgb(174, 228, 140));
    const uint16_t skinSpot   = shadeC(f3Rgb(102, 176, 104));
    const uint16_t skinShade  = shadeC(f3Rgb(112, 178, 118));
    const uint16_t skinCream  = shadeC(f3Rgb(244, 244, 184));
    const uint16_t eyeWhite   = shadeC(f3Rgb(255, 254, 248));
    const uint16_t starGold   = shadeC(f3Rgb(255, 236, 118));
    const uint16_t blushCol   = shadeC(f3Rgb(255, 150, 148));
    const uint16_t mouthFill  = shadeC(f3Rgb(255, 206, 196));

    // ===============================================================================================
    // Pass 1: Opaque Tri-Axial 3D Carapace writing exact world Z into MicroZBuf!
    // ===============================================================================================
    const float Lx = scTurtle.Lx, Ly = scTurtle.Ly, Lz = scTurtle.Lz;
    const float causticGain = scTurtle.causticGain;
    const int causticPhaseI = scTurtle.causticPhaseI;
    const uint32_t causticPack = scTurtle.causticPack;
    {
    const float Hx = scTurtle.Hx, Hy = scTurtle.Hy, Hz = scTurtle.Hz;
    const float bounceGain = scTurtle.bounceGain;
    const uint32_t rimPack = scTurtle.rimPack, specPack = scTurtle.specPack;
    const uint32_t shadePack = scTurtle.shadePack, bouncePack = scTurtle.bouncePack;
    const uint32_t fogPack = scTurtle.fogPack, inkBotPack = scTurtle.inkBotPack, inkTopPack = scTurtle.inkTopPack;
    const float keyGain = scTurtle.keyGain * 0.72f, shadeGain = scTurtle.shadeGain, specGain = scTurtle.specGain * 0.72f;

    const uint16_t shellRim  = applyTint(f3Rgb(62, 146, 92), rMap, gMap, bMap);
    const uint16_t shellLip  = applyTint(f3Rgb(220, 238, 150), rMap, gMap, bMap);
    const uint16_t plastronC = applyTint(f3Rgb(246, 240, 176), rMap, gMap, bMap);
    const uint16_t *const shellTex = cache->turtleShell;
    const int8_t *const bevelTex = cache->turtleBevel;

    const int iBoundX = hasTilt ? (fastCeilI(rx * fabsf(cTilt) + ry * fabsf(sTilt)) + 2) : (fastCeilI(rx) + 1);
    const int iBoundY = hasTilt ? (fastCeilI(rx * fabsf(sTilt) + ry * fabsf(cTilt)) + 2) : (fastCeilI(ry) + 1);
    const bool hdMode = (lit != nullptr && lit->hdShowcase);

    if (!hdMode) [&]() __attribute__((noinline)) {
        // Pure-integer Q12 1x live-tank Sea Turtle carapace (0 float divs, 48x48 mipmap, ~3.7x faster!)
        const uint16_t *const shMip = cache->turtleShellMip;
        const int8_t *const bvMip = cache->turtleBevelMip;
        const uint32_t inkTopFog = (fogA16 > 0u)
            ? (((inkTopPack * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu) : inkTopPack;
        const uint32_t inkBotFog = (fogA16 > 0u)
            ? (((inkBotPack * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu) : inkBotPack;
        const uint16_t inkTopOut = uint16_t(inkTopFog | (inkTopFog >> 16));
        const uint16_t inkBotOut = uint16_t(inkBotFog | (inkBotFog >> 16));
        const int32_t invRxQ12 = int32_t(invRx * 4096.0f + 0.5f);
        const int32_t invRyQ12 = int32_t(invRy * 4096.0f + 0.5f);
        const int32_t dNxDxQ12 = hasTilt ? int32_t(cTilt * invRx * 4096.0f) : invRxQ12;
        const int32_t dNyDxQ12 = hasTilt ? int32_t(-sTilt * invRy * 4096.0f) : 0;
        const int32_t caQ12 = int32_t(ca * 4096.0f), saQ12 = int32_t(sa * 4096.0f);
        const int32_t zMulNxQ6 = int32_t(zMulNx * 64.0f), zMulNzQ6 = int32_t(zMulNz * 64.0f);
        const int32_t LxQ12 = int32_t(Lx * 4096.0f), LyQ12 = int32_t(Ly * 4096.0f), LzQ12 = int32_t(Lz * 4096.0f);
        const int32_t keyKQ8 = int32_t(keyGain * (0.58f * 4.4f * 256.0f));
        const int32_t shadeKQ8 = int32_t(shadeGain * (0.78f * 7.0f * 256.0f));
        const int32_t shadePlKQ8 = int32_t(shadeGain * (0.42f * 4.0f * 256.0f));
        const int32_t bounceKQ8 = int32_t(bounceGain * (1.38f * 5.2f * 256.0f));
        const int32_t bouncePlKQ8 = int32_t(std::max(bounceGain, 0.35f) * (1.38f * 5.2f * 256.0f));
        static constexpr int32_t kBayQ8[4] = {32, 160, 224, 96};
        const int zOx = zBuf.data ? zBuf.ox : 0, zOy = zBuf.data ? zBuf.oy : 0;
        const int zW = zBuf.data ? zBuf.w : 0, zH = zBuf.data ? zBuf.h : 0;
        int16_t *const zData = zBuf.data;
        const int dyStart = std::max(-iBoundY, 26 - drawY);
        const int dyEnd   = std::min( iBoundY, H - 1 - drawY);
        const int baseDxStart = std::max(-iBoundX, -cx);
        const int baseDxEnd   = std::min( iBoundX, W - 1 - cx);

        for (int dy = dyStart; dy <= dyEnd; ++dy) {
            const int sy = drawY + dy;
            int dxStart = baseDxStart, dxEnd = baseDxEnd;
            if (!hasTilt) {
                const int32_t nyRowRaw = dy * invRyQ12;
                const int32_t nyRow = (nyRowRaw > 901) ? (901 + (((nyRowRaw - 901) * 5407) >> 12)) : nyRowRaw;
                const int32_t nyRow2 = (nyRow * nyRow) >> 12;
                if (nyRow2 > 4424) continue;
                const int32_t remX = 4424 - nyRow2;
                const int lutX = (remX >= 4096) ? 0 : std::min(256, int((4096 - remX) >> 4));
                const int rowLimX = fastCeilI(float(gNzLutQ12[lutX]) * rx * (1.06f / 4096.0f)) + 2;
                dxStart = std::max(baseDxStart, -rowLimX);
                dxEnd   = std::min(baseDxEnd,    rowLimX);
                if (dxStart > dxEnd) continue;
            }
            uint16_t *const dstRow = p + sy * W;
            const int zLy = sy - zOy;
            int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
            const int bRow = (sy & 1) << 1;
            int32_t nxQ = hasTilt ? int32_t((float(dxStart) * cTilt + float(dy) * sTilt) * invRx * 4096.0f) : (dxStart * invRxQ12);
            int32_t nyRawQ = hasTilt ? int32_t((-float(dxStart) * sTilt + float(dy) * cTilt) * invRy * 4096.0f) : (dy * invRyQ12);
            for (int dx = dxStart; dx <= dxEnd; ++dx, nxQ += dNxDxQ12, nyRawQ += dNyDxQ12) {
                const int32_t nx2 = (nxQ * nxQ) >> 12;
                if (nx2 > 4588) continue;
                const int32_t nyQ = (nyRawQ > 901) ? (901 + (((nyRawQ - 901) * 5407) >> 12)) : nyRawQ;
                const int32_t ny2 = (nyQ * nyQ) >> 12;
                const int32_t rShape = nx2 + ny2;
                if (rShape > 4424) continue;
                const int sx = cx + dx;
                const bool zInX = (zRow != nullptr && unsigned(sx - zOx) < unsigned(zW));
                if (rShape > 3564) {
                    if (zInX && rShape <= 4055) {
                        const int16_t zSil = static_cast<int16_t>((nxQ * zMulNxQ6) >> 12);
                        if (zSil > zRow[sx]) zRow[sx] = zSil;
                    }
                    const bool topEdge = (nyQ < -737);
                    const uint32_t covQ8 = std::min<uint32_t>(256u, uint32_t((4424 - rShape) * 1970) >> 12);
                    const unsigned edgeA = (covQ8 * (topEdge ? 192u : 224u) + 2048u) >> 12;
                    if (edgeA > 0u) blendPixel(dstRow[sx], topEdge ? inkTopOut : inkBotOut, edgeA);
                    continue;
                }
                const int32_t nzQ = int32_t(gNzLutQ12[std::min(256, int(rShape >> 4))]);
                if (zInX) {
                    const int16_t zPx = static_cast<int16_t>((nxQ * zMulNxQ6 + nzQ * zMulNzQ6) >> 12);
                    if (zPx > zRow[sx]) zRow[sx] = zPx;
                }
                uint16_t col;
                int32_t scuteBevQ12 = 0;
                bool isPlastron = false;
                if (nyQ > 2294) { col = plastronC; isPlastron = true; }
                else if (nyQ > 1884) col = shellLip;
                else if (nyQ > 1638) col = shellRim;
                else {
                    const int32_t lxLoc = (nxQ * caQ12 + nzQ * saQ12) >> 12;
                    const int32_t lzLoc = (-nxQ * saQ12 + nzQ * caQ12) >> 12;
                    const int ix0 = std::min(ShellMipDim - 1, std::max(0, int((98304 + ((lxLoc * 3008) >> 7)) >> 12)));
                    const int iz0 = std::min(ShellMipDim - 1, std::max(0, int((98304 + ((lzLoc * 3008) >> 7)) >> 12)));
                    const int idxM = iz0 * ShellMipDim + ix0;
                    col = shMip[idxM];
                    if (rMap) col = uint16_t((rMap[(col >> 11) & 31u] << 11) | (gMap[(col >> 5) & 63u] << 5) | bMap[col & 31u]);
                    scuteBevQ12 = int32_t(bvMip[idxM]) * 61; // 0.015 * 4096 = 61.4
                }
                uint32_t s = packRgb565(col);
                const int32_t bdQ8 = kBayQ8[bRow | (sx & 1)];
                const int32_t ndotl = ((nxQ * LxQ12 + nyQ * LyQ12 + nzQ * LzQ12) >> 12) + scuteBevQ12 + (isPlastron ? 901 : 0);
                if (ndotl > 655) {
                    const unsigned da = std::min(4u, static_cast<unsigned>((((ndotl - 655) * keyKQ8 >> 12) + bdQ8) >> 8));
                    if (da > 0u) s = ((s * (16u - da) + rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
                } else {
                    const unsigned maxSh = isPlastron ? 4u : 7u;
                    const int32_t sk = isPlastron ? shadePlKQ8 : shadeKQ8;
                    const unsigned saQ = std::min(maxSh, static_cast<unsigned>((((655 - ndotl) * sk >> 12) + bdQ8) >> 8));
                    if (saQ > 0u) s = ((s * (16u - saQ) + shadePack * saQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
                if (nyQ > 983 && (bounceKQ8 > 2 || isPlastron)) {
                    const int32_t bk = isPlastron ? bouncePlKQ8 : bounceKQ8;
                    const unsigned ba = std::min(5u, static_cast<unsigned>((((nyQ - 983) * bk >> 12) + bdQ8) >> 8));
                    if (ba > 0u) s = ((s * (16u - ba) + bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
                if (rShape > 3359) {
                    const unsigned irA = std::min(6u, static_cast<unsigned>(((rShape - 3359) * 120 + 2048) >> 12));
                    if (irA > 0u) {
                        const uint32_t ip = (nyQ < -737) ? inkTopPack : inkBotPack;
                        s = ((s * (16u - irA) + ip * irA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    }
                }
                if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[sx] = uint16_t(s | (s >> 16));
            }
        }
    }();
    else [&]() __attribute__((noinline)) {
    static constexpr float bayerS[4] = {0.125f, 0.625f, 0.875f, 0.375f};

    for (int dy = -iBoundY; dy <= iBoundY; ++dy) {
        const int sy = drawY + dy;
        if (sy < 26 || sy >= H) continue;
        uint16_t *dstRow = p + sy * W;
        const int bRow = (sy & 1) << 1;
        const float fDy = float(dy);
        for (int dx = -iBoundX; dx <= iBoundX; ++dx) {
            const int sx = cx + dx;
            if (unsigned(sx) >= unsigned(W)) continue;
            const float fDx = float(dx);
            const float lxScr = hasTilt ? (fDx * cTilt + fDy * sTilt) : fDx;
            const float lyScr = hasTilt ? (-fDx * sTilt + fDy * cTilt) : fDy;
            const float nx = lxScr * invRx;
            const float nx2 = nx * nx;
            if (nx2 > 1.12f) continue;

            const float nyRaw = lyScr * invRy;
            const float ny = (nyRaw > 0.22f) ? (0.22f + (nyRaw - 0.22f) * 1.32f) : nyRaw;
            const float ny2 = ny * ny;
            if (ny2 > 1.12f) continue;

            const float rShape = nx2 + ny2;
            if (rShape > 1.08f) continue;
            if (rShape > 0.87f) {
                if (rShape <= 0.99f) {
                    zBuf.write(sx, sy, static_cast<int16_t>(clampf((nx * zMulNx) * 64.0f, -31000.0f, 31000.0f)));
                }
                const bool topEdge = (ny < -0.18f);
                uint32_t ip = topEdge ? inkTopPack : inkBotPack;
                if (fogA16 > 0u) ip = ((ip * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                const float cov = clampf((1.08f - rShape) * (1.0f / 0.13f), 0.0f, 1.0f);
                const unsigned edgeA = static_cast<unsigned>(cov * (topEdge ? 12.0f : 14.0f) + 0.5f);
                if (edgeA > 0u) blendPixel(dstRow[sx], uint16_t(ip | (ip >> 16)), edgeA);
                continue;
            }
            const float shellInnerRimT = (rShape > 0.82f) ? ((rShape - 0.82f) * (1.0f / 0.05f)) : 0.0f;

            const float nz = gNzLut[std::min(256, int(rShape * 256.0f))];
            const float wzPx = nx * zMulNx + nz * zMulNz;
            zBuf.write(sx, sy, static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f)));

            const float lxLoc = nx * ca + nz * sa;
            const float lzLoc = -nx * sa + nz * ca;

            uint16_t col;
            float scuteBevel = 0.0f;
            bool isPlastron = false;
            // Full proud high-domed emerald hexagonal carapace down to ny=0.46 + slim golden marginal lip & warm plastron (matching sea-turtle.png!)
            if (ny > 0.56f) {
                col = plastronC; isPlastron = true;
            } else if (ny > 0.46f) {
                col = shellLip;
            } else if (ny > 0.40f) {
                col = shellRim;
            } else {
                const float fxS = clampf(lxLoc * 0.5f + 0.5f, 0.0f, 1.0f) * float(ShellDim - 1);
                const float fzS = clampf(lzLoc * 0.5f + 0.5f, 0.0f, 1.0f) * float(ShellDim - 1);
                if (lit != nullptr && lit->hdShowcase) {
                    // Fish Guide zoomed showcase: full 2x2 SWAR bilinear carapace & scute-bevel on 96x96 HD shell!
                    const int ix0 = int(fxS), ix1 = (ix0 < ShellDim - 1) ? (ix0 + 1) : ix0;
                    const int iz0 = int(fzS), iz1 = (iz0 < ShellDim - 1) ? (iz0 + 1) : iz0;
                    const unsigned fuS = static_cast<unsigned>((fxS - float(ix0)) * 16.0f);
                    const unsigned fvS = static_cast<unsigned>((fzS - float(iz0)) * 16.0f);
                    const uint16_t *sRow0 = shellTex + iz0 * ShellDim;
                    const uint16_t *sRow1 = shellTex + iz1 * ShellDim;
                    col = bilerp565(sRow0[ix0], sRow0[ix1], sRow1[ix0], sRow1[ix1], fuS, fvS);
                    if (rMap) col = applyTint(col, rMap, gMap, bMap);
                    const int8_t *bRow0 = bevelTex + iz0 * ShellDim;
                    const int8_t *bRow1 = bevelTex + iz1 * ShellDim;
                    const int bvTop = int(bRow0[ix0]) * int(16u - fuS) + int(bRow0[ix1]) * int(fuS);
                    const int bvBot = int(bRow1[ix0]) * int(16u - fuS) + int(bRow1[ix1]) * int(fuS);
                    scuteBevel = float(bvTop * int(16u - fvS) + bvBot * int(fvS)) * (0.015f / 256.0f);
                } else {
                    // Live 1x tank: 1-tap lookup on 48x48 box-filtered shell & bevel mipmap (4x fewer OPI PSRAM D-Cache misses!)
                    const int ix0 = std::min(ShellMipDim - 1, std::max(0, int(lxLoc * 23.5f + 24.0f)));
                    const int iz0 = std::min(ShellMipDim - 1, std::max(0, int(lzLoc * 23.5f + 24.0f)));
                    col = cache->turtleShellMip[iz0 * ShellMipDim + ix0];
                    if (rMap) col = applyTint(col, rMap, gMap, bMap);
                    scuteBevel = float(cache->turtleBevelMip[iz0 * ShellMipDim + ix0]) * 0.015f;
                }
            }

            uint32_t s = packRgb565(col);
            static constexpr float kToothTurtle[8] = {-0.075f, -0.050f, -0.025f, 0.0f, 0.025f, 0.050f, 0.075f, 0.100f};
            const unsigned tooth = ((unsigned(sx) * 73u ^ unsigned(sy) * 139u) & 7u);
            const float bd = bayerS[bRow | (sx & 1)] + kToothTurtle[tooth];
            const float ndotl = nx * Lx + ny * Ly + nz * Lz + scuteBevel + (isPlastron ? 0.22f : 0.0f);
            const float fres = (ny < 0.14f) ? ((1.0f - nz) * (1.0f - nz) * clampf(0.42f - ny * 0.58f, 0.0f, 0.85f) * 0.52f) : 0.0f;
            if (ndotl > 0.16f) {
                const unsigned da = std::min(4u, static_cast<unsigned>(clampf((ndotl - 0.16f) * keyGain * 0.58f + fres * 0.65f, 0.0f, 1.0f) * 4.4f + bd));
                if (da > 0u) s = ((s * (16u - da) + rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const unsigned maxSh = isPlastron ? 4u : 7u;
                const unsigned saQ = std::min(maxSh, static_cast<unsigned>(clampf((0.16f - ndotl) * shadeGain * (isPlastron ? 0.42f : 0.78f), 0.0f, 0.88f) * float(maxSh) + bd));
                if (saQ > 0u) s = ((s * (16u - saQ) + shadePack * saQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                if (fres > 0.16f && ny < 0.02f) {
                    const unsigned fa = std::min(4u, static_cast<unsigned>(fres * 4.5f + bd));
                    if (fa > 0u) s = ((s * (16u - fa) + rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            // Dancing water caustics across sunlit emerald carapace dome!
            if (!isPlastron && ny < -0.18f && causticGain > 0.05f) {
                const unsigned c1 = unsigned((sx * 3 + sy * 2 + causticPhaseI) >> 1) & 63u;
                const unsigned c2 = unsigned((sx * 2 - sy * 3 - (causticPhaseI >> 1)) >> 1) & 63u;
                const unsigned cw = (unsigned(kCausticLut[c1]) * unsigned(kCausticLut[c2])) >> 4;
                if (cw > 2u) {
                    const unsigned caQ = std::min(5u, static_cast<unsigned>(float(cw) * (-ny - 0.18f) * causticGain * 0.55f + bd));
                    if (caQ > 0u) s = ((s * (16u - caQ) + causticPack * caQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if ((bounceGain > 0.02f || isPlastron) && ny > 0.24f) {
                const float effB = std::max(bounceGain, isPlastron ? 0.35f : 0.0f);
                const unsigned ba = std::min(5u, static_cast<unsigned>((ny - 0.24f) * 1.38f * effB * 5.2f + bd));
                if (ba > 0u) s = ((s * (16u - ba) + bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (!isPlastron && ny < 0.18f) {
                const float ndoth = nx * Hx + ny * Hy + nz * Hz;
                if (ndoth > 0.76f) {
                    const float sp2 = ndoth * ndoth, sp4 = sp2 * sp2, sp8 = sp4 * sp4;
                    const unsigned ga = std::min(4u, static_cast<unsigned>(clampf(sp8 * 1.15f * specGain, 0.0f, 1.0f) * 4.2f + bd));
                    if (ga > 0u) s = ((s * (16u - ga) + specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (shellInnerRimT > 0.0f) {
                const unsigned irA = std::min(6u, static_cast<unsigned>(shellInnerRimT * 6.0f + 0.5f));
                if (irA > 0u) {
                    const uint32_t ip = (ny < -0.18f) ? inkTopPack : inkBotPack;
                    s = ((s * (16u - irA) + ip * irA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }
    }();
    }

    // ===============================================================================================
    // Pass 2: Z-Buffered Proudly Lifted Arched 3D Swan-Neck + Plump Spotted Storybook Smiling Head!
    // ===============================================================================================
    const bool hdTurtle = (lit != nullptr && lit->hdShowcase);
    int headHatX = cx, headHatY = std::max(9, drawY - int(ry) - 4);
    const float napClamped = clampf(napPose, 0.0f, 1.0f);
    const float headNodY = tucked ? 0.0f : (-tk.bodyLift * 0.08f + 0.16f * napClamped);
    const float headLx = tucked ? 0.66f : 1.26f;
    const float headLy = (tucked ? -0.02f : -0.50f) + headNodY;
    float hdWx = 0.0f, hdWy = 0.0f, hdWz = 0.0f;
    rotShellPx(headLx, headLy, 0.0f, hdWx, hdWy, hdWz);

    {
    const auto drawTurtleNeckAndHead = [&]() __attribute__((noinline)) {
        if (!tucked) {
            static constexpr float c8[8] = {1.0f, 0.707107f, 0.0f, -0.707107f, -1.0f, -0.707107f, 0.0f, 0.707107f};
            static constexpr float s8[8] = {0.0f, 0.707107f, 1.0f,  0.707107f,  0.0f, -0.707107f, -1.0f, -0.707107f};
            static constexpr float c6[6] = {1.0f, 0.5f, -0.5f, -1.0f, -0.5f, 0.5f};
            static constexpr float s6[6] = {0.0f, 0.866025f, 0.866025f, 0.0f, -0.866025f, -0.866025f};
            const int neckSegs = hdTurtle ? 2 : 1;
            const int nSides = hdTurtle ? 8 : 6;
            const float *cTbl = hdTurtle ? c8 : c6;
            const float *sTbl = hdTurtle ? s8 : s6;
            auto &neckRing = cache->meshScratch.neckRing;
            TriShaderParams neckSh{};
            neckSh.kind = TriShaderKind::Peduncle;
            neckSh.colA = skinMint;
            neckSh.colB = skinCream;
            neckSh.colC = skinShade;
            neckSh.specMul = 0.32f;
            neckSh.sssBase = 0.08f;
            neckSh.flags = hdTurtle ? 16u : (16u | 64u);

            for (int seg = 0; seg < neckSegs; ++seg) {
                float ringWz[2][8];
                for (int r = 0; r < 2; ++r) {
                    const float sf = hdTurtle ? (float(seg + r) * 0.5f) : float(r);
                    // Graceful upward-curving swan-neck arch emerging from under front shell rim up to proud head!
                    const float nlx = (0.68f + sf * 0.56f) * ax;
                    const float nly = (0.14f * (1.0f - sf) + headLy * sf + 0.18f * sf * (1.0f - sf)) * by;
                    const float rad = (4.2f - sf * 0.55f) * scale;
                    const float neckAo = 0.06f + (1.0f - sf) * (1.0f - sf) * 0.24f;
                    for (int k = 0; k < nSides; ++k) {
                        const float pY = nly + sTbl[k] * rad;
                        const float pZ = cTbl[k] * rad;
                        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                        rotUnit(nlx, pY, pZ, wx, wy, wz);
                        ringWz[r][k] = wz;
                        float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
                        rotUnit(0.24f, sTbl[k] * 0.88f, cTbl[k] * 0.88f, wnx, wny, wnz);
                        neckRing[r][k] = {float(cx) + wx, float(drawY) + wy, sf, sTbl[k], wnx, wny, wnz, neckAo, wz};
                    }
                }
                int fOrd[8] = {0, 1, 2, 3, 4, 5, 6, 7};
                float fZ[8];
                for (int k = 0; k < nSides; ++k) {
                    const int kn = (k + 1) % nSides;
                    fZ[k] = 0.25f * (ringWz[0][k] + ringWz[0][kn] + ringWz[1][k] + ringWz[1][kn]);
                }
                for (int a = 1; a < nSides; ++a) {
                    const int key = fOrd[a];
                    const float kz = fZ[key];
                    int b = a - 1;
                    while (b >= 0 && fZ[fOrd[b]] > kz) { fOrd[b + 1] = fOrd[b]; --b; }
                    fOrd[b + 1] = key;
                }
                for (int fi = 0; fi < nSides; ++fi) {
                    const int k = fOrd[fi];
                    const int kn = (k + 1) % nSides;
                    if (!hdTurtle && (neckRing[0][k].nz + neckRing[0][kn].nz + neckRing[1][k].nz + neckRing[1][kn].nz) < -0.72f) continue;
                    rasterTri3D(p, neckRing[0][k], neckRing[1][k], neckRing[1][kn], scTurtle, neckSh, &zBuf, true, 0, 0.34f);
                    rasterTri3D(p, neckRing[0][k], neckRing[1][kn], neckRing[0][kn], scTurtle, neckSh, &zBuf, true, 0, 0.34f);
                }
            }
        }

        const int hcx = cx + int(hdWx + 0.5f);
        const int hcy = drawY + int(hdWy + 0.5f);
        const float hAx = std::max(4.6f, (tucked ? 5.8f : 7.6f) * scale);
        const float hBy = std::max(4.2f, (tucked ? 5.1f : 6.6f) * scale);
        const float hCz = std::max(4.4f, (tucked ? 5.4f : 6.7f) * scale);
        const float hRx = sqrtf(hAx * hAx * cyaw * cyaw + hCz * hCz * syaw * syaw);
        const float hRy = hBy;
        const float invHRx = 1.0f / std::max(1.0f, hRx);
        const float invHRy = 1.0f / std::max(1.0f, hRy);
        const float hCa = (hAx * cyaw) * invHRx;
        const float hSa = (hCz * syaw) * invHRx;
        const float hZMulNx = ((hAx * hAx - hCz * hCz) * cyaw * syaw) * invHRx;
        const float hZMulNz = (hAx * hCz) * invHRx;
        // True 3D rotated crown hat anchor seated snugly on cranium across all yaw & LoopRoll angles!
        float hatDx = 0.0f, hatDy = 0.0f, hatDz = 0.0f;
        rotUnit(-0.06f * hAx, -hBy * 0.86f, 0.0f, hatDx, hatDy, hatDz);
        headHatX = hcx + int(hatDx + 0.5f);
        headHatY = std::max(9, hcy + int(hatDy + 0.5f));

        const int iHRx = hasTilt ? (fastCeilI(hRx * fabsf(cTilt) + hRy * fabsf(sTilt)) + 2) : (fastCeilI(hRx) + 1);
        const int iHRy = hasTilt ? (fastCeilI(hRx * fabsf(sTilt) + hRy * fabsf(cTilt)) + 2) : (fastCeilI(hRy) + 1);
        const uint32_t rimP = scTurtle.rimPack, shP = scTurtle.shadePack, fogP = scTurtle.fogPack;
        static constexpr float bayerH[4] = {0.125f, 0.625f, 0.875f, 0.375f};

        const int hDy0 = std::max(-iHRy, 26 - hcy);
        const int hDy1 = std::min( iHRy, H - 1 - hcy);
        const int hDxBase0 = std::max(-iHRx, -hcx);
        const int hDxBase1 = std::min( iHRx, W - 1 - hcx);
        const int zOxH = zBuf.data ? zBuf.ox : 0, zOyH = zBuf.data ? zBuf.oy : 0;
        const int zWH = zBuf.data ? zBuf.w : 0, zHH = zBuf.data ? zBuf.h : 0;
        int16_t *const zDataH = zBuf.data;
        const float hdWz64 = hdWz * 64.0f, hZMulNx64 = hZMulNx * 64.0f, hZMulNz64 = hZMulNz * 64.0f;

        for (int dy = hDy0; dy <= hDy1; ++dy) {
            const int sy = hcy + dy;
            const float fDy = float(dy);
            int hDx0 = hDxBase0, hDx1 = hDxBase1;
            if (!hasTilt) {
                const float nyR = fDy * invHRy;
                const float nyR2 = nyR * nyR;
                if (nyR2 > 1.09f) continue;
                const float remX = 1.09f - nyR2;
                const int lutX = (remX >= 1.0f) ? 0 : std::min(256, int((1.0f - remX) * 256.0f));
                const int limX = fastCeilI(gNzLut[lutX] * hRx * 1.06f) + 2;
                hDx0 = std::max(hDxBase0, -limX);
                hDx1 = std::min(hDxBase1,  limX);
                if (hDx0 > hDx1) continue;
            }
            uint16_t *const dstRow = p + sy * W;
            const int zLy = sy - zOyH;
            int16_t *const zRow = (zDataH && unsigned(zLy) < unsigned(zHH)) ? (zDataH + zLy * zWH - zOxH) : nullptr;
            const int bRow = (sy & 1) << 1;
            for (int dx = hDx0; dx <= hDx1; ++dx) {
                const int sx = hcx + dx;
                const float fDx = float(dx);
                const float lxH = hasTilt ? (fDx * cTilt + fDy * sTilt) : fDx;
                const float lyH = hasTilt ? (-fDx * sTilt + fDy * cTilt) : fDy;
                const float nx = lxH * invHRx;
                const float ny = lyH * invHRy;
                const float r2 = nx * nx + ny * ny;
                if (r2 > 1.08f) continue;
                const float nz = (r2 > 0.84f) ? 0.0f : gNzLut[std::min(256, int(r2 * 256.0f))];
                const int16_t zQ = static_cast<int16_t>(clampf(hdWz64 + nx * hZMulNx64 + nz * hZMulNz64, -31000.0f, 31000.0f));
                if (zRow && unsigned(sx - zOxH) < unsigned(zWH)) {
                    if (zQ < zRow[sx]) continue;
                    if (r2 <= 0.98f) zRow[sx] = zQ;
                }
                if (r2 > 0.84f) {
                    const bool topEdge = (ny < -0.20f);
                    const uint16_t ec = topEdge ? inkTopCol : inkCol;
                    const float cov = clampf((1.08f - r2) * (1.0f / 0.14f), 0.0f, 1.0f);
                    const unsigned edgeA = static_cast<unsigned>(cov * (topEdge ? 12.0f : 14.0f) + 0.5f);
                    if (edgeA > 0u) blendPixel(dstRow[sx], ec, edgeA);
                    continue;
                }
                const float hxLoc = nx * hCa + nz * hSa;
                const float hzLoc = fabsf(-nx * hSa + nz * hCa);
                // Smooth warm golden-lime crown -> sunlit mint cheek -> creamy chin gradient (ZERO harsh dark helmet cap!)
                uint16_t base = (ny > 0.12f)
                    ? lerp565Fast(skinMint, skinCream, static_cast<unsigned>(clampf((ny - 0.12f) * (16.0f / 0.62f), 0.0f, 16.0f)))
                    : lerp565Fast(skinMint, skinShade, static_cast<unsigned>(clampf((-ny - 0.38f) * (10.0f / 0.55f), 0.0f, 7.0f)));
                if (ny < -0.06f && hxLoc < 0.44f) {
                    const float sp0 = (hxLoc + 0.16f) * (hxLoc + 0.16f) * 14.0f + (ny + 0.52f) * (ny + 0.52f) * 18.0f + (hzLoc - 0.34f) * (hzLoc - 0.34f) * 14.0f;
                    const float sp1 = (hxLoc + 0.44f) * (hxLoc + 0.44f) * 18.0f + (ny + 0.24f) * (ny + 0.24f) * 18.0f + (hzLoc - 0.52f) * (hzLoc - 0.52f) * 14.0f;
                    const float sp2 = (hxLoc - 0.12f) * (hxLoc - 0.12f) * 20.0f + (ny + 0.64f) * (ny + 0.64f) * 22.0f + (hzLoc - 0.18f) * (hzLoc - 0.18f) * 20.0f;
                    if (sp0 < 0.44f || sp1 < 0.38f || sp2 < 0.34f) base = skinSpot;
                }
                uint32_t s = packRgb565(base);
                const float bd = bayerH[bRow | (sx & 1)];
                const float ndotl = nx * Lx + ny * Ly + nz * Lz;
                if (ndotl > 0.16f) {
                    const unsigned da = std::min(4u, static_cast<unsigned>(clampf((ndotl - 0.16f) * 4.4f, 0.0f, 4.0f) + bd));
                    if (da > 0u) s = ((s * (16u - da) + rimP * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
                } else {
                    const unsigned saQ = std::min(6u, static_cast<unsigned>(clampf((0.16f - ndotl) * 5.4f, 0.0f, 6.0f) + bd));
                    if (saQ > 0u) s = ((s * (16u - saQ) + shP * saQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
                if (hdTurtle && ny < -0.18f && causticGain > 0.05f) {
                    const unsigned c1 = unsigned((sx * 3 + sy * 2 + causticPhaseI) >> 1) & 63u;
                    const unsigned c2 = unsigned((sx * 2 - sy * 3 - (causticPhaseI >> 1)) >> 1) & 63u;
                    const unsigned cw = (unsigned(kCausticLut[c1]) * unsigned(kCausticLut[c2])) >> 4;
                    if (cw > 3u) {
                        const unsigned caQ = std::min(4u, static_cast<unsigned>(float(cw) * (-ny - 0.18f) * causticGain * 0.45f + bd));
                        if (caQ > 0u) s = ((s * (16u - caQ) + causticPack * caQ + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    }
                }
                if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogP * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[sx] = uint16_t(s | (s >> 16));
            }
        }

        // Smooth Grazing-Fade Sub-Pixel 3D Turtle Eyes (with Live 3D Gaze Tracking + Baby Boost!) & Rosy Cheeks
        const float rEyeF = clampf(2.60f * scale * (isBaby ? 1.35f : 1.0f), 1.4f, 3.8f);
        for (int side = -1; side <= 1; side += 2) {
            const float exL = 0.46f, eyL = -0.14f, ezL = float(side) * 0.72f;
            float eWx = 0.0f, eWy = 0.0f, eWz = 0.0f;
            rotUnit(exL * hAx, eyL * hBy, ezL * hCz, eWx, eWy, eWz);
            float enx = 0.0f, eny = 0.0f, enz = 0.0f;
            rotUnit(exL / hAx, eyL / hBy, ezL / hCz, enx, eny, enz);
            const float eNL2 = enx * enx + eny * eny + enz * enz;
            const float vis = (eNL2 > 1e-8f) ? (enz * invSqrtFast(eNL2)) : 0.0f;
            const float eyeFade = clampf((vis - 0.10f) * (1.0f / 0.28f), 0.0f, 1.0f);
            if (eyeFade < 0.03f) continue;

            const float ecx = float(hcx) + eWx * 0.94f;
            const float ecy = float(hcy) + eWy * 0.92f;
            const int16_t ezQ = static_cast<int16_t>(clampf((hdWz + eWz) * 64.0f, -31000.0f, 31000.0f));
            if (ecx < 2.0f || ecx >= float(W - 2) || ecy < 27.0f || ecy >= float(H - 2)) continue;
            const float erxF = rEyeF * clampf(0.45f + vis * 0.58f, 0.45f, 1.0f);

            drawSoftEyeEllipse(p, ecx, ecy + rEyeF + 0.7f, 2.0f * scale * (0.5f + 0.5f * vis), 1.25f * scale,
                               blushCol, ((rosyBlush || reaction > 0.25f) ? 11.5f : (glassPeek ? 9.5f : 8.5f)) * eyeFade, &zBuf, ezQ);

            const int ex = int(ecx + 0.5f), ey = int(ecy + 0.5f);
            const int erx = std::max(1, int(erxF + 0.35f));
            const unsigned eyeA = static_cast<unsigned>(eyeFade * 15.0f + 0.5f);
            const float gxShift = clampf(float(gazeX), -1.0f, 1.0f) * clampf(0.55f + 0.45f * vis, 0.45f, 1.0f) * clampf(erxF * 0.38f, 0.55f, 1.10f);
            const float gyShift = clampf(float(gazeY), -1.0f, 1.0f) * clampf(rEyeF * 0.34f, 0.50f, 0.95f);

            const bool turtleCozyNap = (napClamped > 0.60f && eyeExpr == EyeExpr::Normal);
            if (eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy || turtleCozyNap) {
                const bool happyArc = (eyeExpr == EyeExpr::Happy);
                const bool sleepyArc = (eyeExpr == EyeExpr::Sleepy || turtleCozyNap);
                for (int ox = -erx; ox <= erx; ++ox) {
                    const int curve = happyArc ? (std::abs(ox) == erx ? 1 : (ox == 0 ? -1 : 0))
                                    : sleepyArc ? (std::abs(ox) == erx ? 0 : 1)
                                    : (ox == 0 ? 1 : 0);
                    if (ex + ox >= 0 && ex + ox < W && ey + curve >= 27 && ey + curve < H && zBuf.test(ex + ox, ey + curve, ezQ, 96)) {
                        blendPixel(p[(ey + curve) * W + (ex + ox)], inkCol, eyeA);
                        if (sleepyArc && std::abs(ox) < erx && ey + curve + 1 < H && zBuf.test(ex + ox, ey + curve + 1, ezQ, 96)) {
                            blendPixel(p[(ey + curve + 1) * W + (ex + ox)], inkCol, eyeA >> 1);
                        }
                    }
                }
            } else if (eyeExpr == EyeExpr::Starry) {
                drawSoftEyeEllipse(p, ecx, ecy, erxF, rEyeF, inkCol, 15.0f * eyeFade, &zBuf, ezQ);
                if (eyeFade > 0.4f && zBuf.test(ex, ey, ezQ, 96)) {
                    blendPixel(p[ey * W + ex], eyeWhite, eyeA);
                    if (ex > 0) blendPixel(p[ey * W + ex - 1], starGold, eyeA);
                    if (ex + 1 < W) blendPixel(p[ey * W + ex + 1], starGold, eyeA);
                }
            } else {
                uint16_t turtleBounce = applyTint(f3Rgb(110, 190, 186), rMap, gMap, bMap);
                uint16_t turtleLidSh  = applyTint(f3Rgb(176, 198, 212), rMap, gMap, bMap);
                if (fogA16 > 0u) {
                    blendPixel(turtleBounce, fogCol, fogA16);
                    blendPixel(turtleLidSh, fogCol, fogA16);
                }
                if ((gazeX != 0 || gazeY != 0) && erxF >= 1.5f) {
                    drawGlossyScleraEllipse(p, ecx - gxShift * 0.35f, ecy - gyShift * 0.35f, erxF, rEyeF, eyeWhite, turtleLidSh, 11.0f * eyeFade, &zBuf, ezQ);
                }
                drawGlossyIrisEllipse(p, ecx + gxShift * 0.45f, ecy + gyShift * 0.45f, erxF, rEyeF, inkCol, turtleBounce, eyeWhite, 15.2f * eyeFade, &zBuf, ezQ);
            }
        }

        // Cute tiny nostril dot on the Baby Sea Turtle's snout (matching sea-turtle.png!)
        for (int side = -1; side <= 1; side += 2) {
            float nWx = 0.0f, nWy = 0.0f, nWz = 0.0f;
            rotUnit(0.84f * hAx, -0.06f * hBy, float(side) * 0.24f * hCz, nWx, nWy, nWz);
            if (nWz > 0.12f * hAx) {
                const int nxP = hcx + int(nWx * 0.94f + 0.5f);
                const int nyP = hcy + int(nWy * 0.93f + 0.5f);
                const int16_t nzQ = static_cast<int16_t>(clampf((hdWz + nWz) * 64.0f, -31000.0f, 31000.0f));
                if (nxP >= 1 && nxP < W - 1 && nyP >= 27 && nyP < H - 1 && zBuf.test(nxP, nyP, nzQ, 96)) {
                    blendPixel(p[nyP * W + nxP], inkCol, 12u);
                }
            }
        }

        // Smooth Grazing-Fade 3D Turtle Smile OR Cute Open 'o' Pellet-Nibble Mouth (Z-tested!)
        const bool turtleOpenO = (eatOpen > 0.20f) || (chewRem > 0.02f && fastSin(chewRem * 26.0f) > 0.15f);
        if (turtleOpenO) {
            float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
            rotUnit(0.95f * hAx, 0.26f * hBy, 0.0f, mxW, myW, mzW);
            const float mFade = clampf((mzW / std::max(4.0f, hAx) + 0.15f) * (1.0f / 0.32f), 0.0f, 1.0f);
            if (mFade > 0.04f) {
                const float mcx = float(hcx) + mxW * 0.94f;
                const float mcy = float(hcy) + myW * 0.93f;
                const int16_t mzQ = static_cast<int16_t>(clampf((hdWz + mzW) * 64.0f, -31000.0f, 31000.0f));
                const float mrx = (eatOpen > 0.55f ? 2.2f : 1.6f) * scale;
                const float mry = (eatOpen > 0.55f ? 2.0f : 1.3f) * scale;
                drawSoftEyeEllipse(p, mcx, mcy, mrx, mry, inkCol, 15.0f * mFade, &zBuf, mzQ);
                drawSoftEyeEllipse(p, mcx, mcy, std::max(0.55f, mrx - 0.65f), std::max(0.55f, mry - 0.65f), mouthFill, 15.0f * mFade, &zBuf, mzQ);
            }
        } else {
            int prevX = -999, prevY = -999;
            for (int k = 0; k < 7; ++k) {
                const float t = (float(k) * (1.0f / 6.0f)) * 2.0f - 1.0f;
                const float a = t * 0.56f;
                const float lx = fastCos(a) * 0.94f, lz = fastSin(a) * 0.66f;
                const float ly = 0.24f + (1.0f - t * t) * 0.14f - 0.06f;
                float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
                rotUnit(lx * hAx, ly * hBy, lz * hCz, mxW, myW, mzW);
                float mnx = 0.0f, mny = 0.0f, mnz = 0.0f;
                rotUnit(lx / hAx, ly / hBy, lz / hCz, mnx, mny, mnz);
                const float mNL2 = mnx * mnx + mny * mny + mnz * mnz;
                const float mFade = clampf(((mNL2 > 1e-8f ? mnz * invSqrtFast(mNL2) : 0.0f) - 0.02f) * (1.0f / 0.24f), 0.0f, 1.0f);
                if (mFade > 0.05f) {
                    const int mx = hcx + int(mxW * 0.94f + 0.5f);
                    const int my = hcy + int(myW * 0.93f + 0.5f);
                    const int16_t mzQ = static_cast<int16_t>(clampf((hdWz + mzW) * 64.0f, -31000.0f, 31000.0f));
                    const unsigned ma = static_cast<unsigned>(mFade * 14.0f + 0.5f);
                    if (mx >= 2 && mx < W - 2 && my >= 27 && my < H - 2 && zBuf.test(mx, my, mzQ, 96)) {
                        blendPixel(p[my * W + mx], inkCol, ma);
                        if (prevX != -999 && std::abs(mx - prevX) <= 3 && std::abs(my - prevY) <= 3) {
                            blendPixel(p[((prevY + my) >> 1) * W + ((prevX + mx) >> 1)], inkCol, (ma * 13u) / 14u);
                        }
                        prevX = mx; prevY = my;
                    }
                } else {
                    prevX = -999;
                }
            }
        }
    };
    drawTurtleNeckAndHead();
    }

    // ===============================================================================================
    // Pass 3: Single-Pass Micro Z-Buffered Hind Paddles, Cute Pointed Tail & Swept Scythe Wings!
    // ===============================================================================================
    {
        float tbWx = 0.0f, tbWy = 0.0f, tbWz = 0.0f;
        float ttWx = 0.0f, ttWy = 0.0f, ttWz = 0.0f;
        const float wag = fastSin(phase * 1.4f) * 0.10f;
        rotShellPx(-0.88f, 0.22f, 0.0f, tbWx, tbWy, tbWz);
        rotShellPx(-1.18f, 0.28f, wag, ttWx, ttWy, ttWz);
        const float x0 = float(cx) + tbWx, y0 = float(drawY) + tbWy;
        const float x1 = float(cx) + ttWx, y1 = float(drawY) + ttWy;
        const float dxT = x1 - x0, dyT = y1 - y0;
        const float lenT2 = dxT * dxT + dyT * dyT;
        if (lenT2 > 0.64f) {
            const float invLenT = invSqrtFast(lenT2);
            const float pxT = -dyT * invLenT * (1.8f * scale), pyT = dxT * invLenT * (1.8f * scale);
            const TriVert3D tv0{x0 + pxT, y0 + pyT, 0.0f, -1.0f, 0.0f, -0.5f, 0.86f, 0.12f, tbWz};
            const TriVert3D tv1{x0 - pxT, y0 - pyT, 0.0f,  1.0f, 0.0f,  0.5f, 0.86f, 0.12f, tbWz};
            const TriVert3D tv2{x1, y1,             1.0f,  0.0f, 0.0f,  0.0f, 1.00f, 0.04f, ttWz};
            TriShaderParams tTailSh{};
            tTailSh.kind = hdTurtle ? TriShaderKind::TurtleTail : TriShaderKind::Solid;
            tTailSh.colA = skinMint;
            tTailSh.colB = skinCream;
            tTailSh.flags = hdTurtle ? 0u : 64u;
            rasterTri3D(p, tv0, tv1, tv2, scTurtle, tTailSh, &zBuf, true, 0);
        }
    }
    // Sort left & right flippers back-to-front so translucent edges overlap cleanly!
    int sides[2] = {-1, 1};
    float sideZ[2] = {0.0f, 0.0f};
    for (int i = 0; i < 2; ++i) {
        float wx = 0.0f, wy = 0.0f;
        rotShellPx(0.34f, 0.20f, float(sides[i]) * 0.66f, wx, wy, sideZ[i]);
    }
    if (sideZ[0] > sideZ[1]) std::swap(sides[0], sides[1]);

    for (int i = 0; i < 2; ++i) {
        const int side = sides[i];
        drawTurtleHindPaddle3D(p, float(cx), float(drawY), ax, by,
                               -0.76f, 0.24f, float(side) * 0.44f, side, tk,
                               yawRad, pitchRad, rollRad, false, 0.12f,
                               rMap, gMap, bMap, lit, 0, cz, wingScale, &zBuf);
    }
    for (int i = 0; i < 2; ++i) {
        const int side = sides[i];
        drawTurtleWingBlade3D(p, float(cx), float(drawY), ax, by,
                              0.26f, 0.28f, float(side) * 0.68f, side, tk,
                              yawRad, pitchRad, rollRad, false, 0.12f,
                              rMap, gMap, bMap, lit, 0, cz, wingScale, &zBuf);
    }

    if (outHatX) *outHatX = headHatX;
    if (outHatY) *outHatY = headHatY;
    if (outHatBehind) *outHatBehind = tucked || (hdWz < -0.16f * cz);
    return true;
}

#include "fish_3d_special.hpp"

} // namespace fish3d
