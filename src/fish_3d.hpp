#pragma once
// Cute-3D Volumetric Fish Helpers, Universal 16-Species Cute-3D Front/Rear Ellipsoid Engine,
// & 100% Spherical 3D Puffed Puffer Engine (v32.0)
// Preserves 100% of our hand-drawn 44x44 crayon sprites in side/3/4 swimming while rendering every
// bilateral species as a plump, adorable, species-authentic 3D ellipsoid/cube/sphere during front/rear
// turnarounds and interactive Fish Guide 3D turntable drags (only 32 KB PSRAM, +0 B internal DRAM!).

namespace fish3d {

static constexpr uint16_t f3Rgb(int r, int g, int b) {
    return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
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
    float rxBase;       // Base 3D front-view horizontal half-width at 1.0x scale
    float ryBase;       // Base 3D front-view vertical half-height at 1.0x scale
    float boxyExp;      // 0 = smooth ellipsoid, 1 = rounded superellipse cube (Yellow Boxfish!)
    float uBody0;       // Solid torso U start in 44x44 sprite
    float uBody1;       // Solid torso U end in 44x44 sprite
    float eyeLat;       // Eye vertical ratio (-up, +down)
    float eyeSpreadZ;   // Eye lateral separation on 3D cheeks [0.46..0.64]
    float eyeR;         // Base chibi eye radius at 1.0x scale
    float pecLen;       // Paired 3D pectoral fin half-width
    float pecH;         // Paired 3D pectoral fin half-height
    FrontFinKind finKind;
    uint16_t finColA;   // Primary fin base RGB565
    uint16_t finColB;   // Secondary fin highlight/accent RGB565
};

static constexpr FrontSpec FrontSpecs[TotalSpeciesCount] = {
    // 0: Goldfish — chubby orange-gold dome + lush twin ruffled veil tail & curved dorsal crest!
    {true,  9.6f, 10.0f, 0.0f, 0.36f, 0.92f, -0.10f, 0.56f, 2.2f, 4.8f, 2.6f, FrontFinKind::VeilSilk,    f3Rgb(244, 134, 48), f3Rgb(255, 222, 146)},
    // 1: Blue Tang — sleek cobalt-blue oval + iconic bright canary-yellow flaring paddles!
    {true,  7.8f,  9.8f, 0.0f, 0.24f, 0.90f, -0.14f, 0.56f, 2.1f, 5.2f, 2.4f, FrontFinKind::Normal,      f3Rgb(255, 216, 56), f3Rgb(255, 244, 144)},
    // 2: Betta — graceful slender torso + dramatic ruffled pastel lavender-rose silk veil!
    {true,  7.0f,  8.4f, 0.0f, 0.48f, 0.92f, -0.12f, 0.56f, 2.0f, 5.2f, 3.0f, FrontFinKind::VeilSilk,    f3Rgb(152, 174, 252), f3Rgb(250, 178, 232)},
    // 3: Clownfish — plump orange-white banded oval + warm orange fins with cozy dark trim!
    {true,  8.8f,  9.4f, 0.0f, 0.24f, 0.92f, -0.10f, 0.56f, 2.1f, 4.8f, 2.6f, FrontFinKind::Normal,      f3Rgb(242, 122, 50), f3Rgb(255, 202, 132)},
    // 4: Pearl Gourami — graceful tall rose-pearl oval + delicate wispy chin feelers!
    {true,  7.2f,  9.6f, 0.0f, 0.26f, 0.92f, -0.14f, 0.56f, 2.1f, 4.6f, 2.4f, FrontFinKind::VeilSilk,    f3Rgb(236, 188, 202), f3Rgb(255, 236, 232)},
    // 5: Guppy — dainty turquoise-mint oval + shimmering fluttering rainbow mosaic ribbon tail behind!
    {true,  6.4f,  7.2f, 0.0f, 0.50f, 0.92f, -0.12f, 0.56f, 1.9f, 4.2f, 2.2f, FrontFinKind::GuppyMosaic, f3Rgb(255, 152, 74), f3Rgb(104, 188, 254)},
    // 6: Congo Puffer — chubby pastel sage-mint sphere (expands with 14 mochi spines when puffed!)
    {true,  9.8f,  9.8f, 0.0f, 0.28f, 0.88f, -0.14f, 0.58f, 2.3f, 4.0f, 2.5f, FrontFinKind::PufferBall,  f3Rgb(248, 212, 118), f3Rgb(255, 240, 186)},
    // 7: Neon Tetra — dainty electric-cyan & ruby streamlined torpedo!
    {true,  5.6f,  6.0f, 0.0f, 0.26f, 0.92f, -0.12f, 0.58f, 1.8f, 3.6f, 1.8f, FrontFinKind::Normal,      f3Rgb(136, 238, 255), f3Rgb(255, 124, 148)},
    // 8: Angelfish — stately tall sculpted silver-gold diamond + sweeping angel sails!
    {true,  6.4f, 11.2f, 0.0f, 0.26f, 0.90f, -0.12f, 0.54f, 2.1f, 4.4f, 2.4f, FrontFinKind::TallAngel,   f3Rgb(244, 228, 174), f3Rgb(186, 220, 244)},
    // 9: Discus — majestic tall turquoise-coral sculpted round disc!
    {true,  7.2f, 11.6f, 0.0f, 0.22f, 0.90f, -0.12f, 0.54f, 2.1f, 4.6f, 2.6f, FrontFinKind::DiscusRim,   f3Rgb(126, 224, 228), f3Rgb(255, 184, 144)},
    // 10: Seahorse — upright exotic sprite
    {false, 0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0},
    // 11: Lionfish — plump candy-striped torso + dramatic radiating spiky crown plumes!
    {true,  8.4f,  9.4f, 0.0f, 0.28f, 0.90f, -0.14f, 0.56f, 2.1f, 6.0f, 3.2f, FrontFinKind::LionSpikes,  f3Rgb(248, 152, 114), f3Rgb(255, 238, 214)},
    // 12: Golden Puffer — chubby sunny buttercup-gold sphere!
    {true,  9.8f,  9.8f, 0.0f, 0.28f, 0.88f, -0.14f, 0.58f, 2.3f, 4.0f, 2.5f, FrontFinKind::PufferBall,  f3Rgb(255, 220, 104), f3Rgb(255, 246, 188)},
    // 13: Coral Puffer — chubby pastel peach-coral & mint sphere!
    {true,  9.8f,  9.8f, 0.0f, 0.28f, 0.88f, -0.14f, 0.58f, 2.2f, 4.0f, 2.5f, FrontFinKind::PufferBall,  f3Rgb(255, 168, 178), f3Rgb(172, 232, 236)},
    // 14: Starlight Jellyfish — already symmetric front-facing sprite
    {false, 0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0},
    // 15: Sakura Axolotl — already 3/4 front-facing smiling sprite
    {false, 0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0},
    // 16: Coral Octopus — already symmetric front-facing sprite
    {false, 0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0},
    // 17: Baby Sea Turtle — exotic articulated sprite
    {false, 0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0},
    // 18: Yellow Boxfish — adorable rounded 3D CUBE with sunny polka dots & kissy 'o' lips!
    {true,  9.4f,  9.2f, 1.0f, 0.26f, 0.88f, -0.14f, 0.58f, 2.2f, 3.8f, 2.4f, FrontFinKind::Normal,      f3Rgb(255, 236, 132), f3Rgb(255, 250, 210)},
    // 19: Tancho Kohaku Koi — porcelain-white plump oval + iconic crimson Tancho crown dot & silky fins!
    {true,  8.8f,  9.0f, 0.0f, 0.28f, 0.92f, -0.12f, 0.56f, 2.1f, 5.4f, 2.8f, FrontFinKind::VeilSilk,    f3Rgb(252, 246, 236), f3Rgb(255, 198, 178)},
    // 20: Smiling Baby Beluga — chubby milky-porcelain melon + iconic upward smile + horizontal fluke!
    {true, 10.2f,  9.6f, 0.0f, 0.26f, 0.92f,  0.00f, 0.56f, 2.0f, 5.6f, 2.8f, FrontFinKind::BelugaNone,  f3Rgb(224, 238, 250), f3Rgb(246, 252, 255)},
    // 21: Ice Leafy Seadragon — exotic frost-frond sprite
    {false, 0,0,0,0,0,0,0,0,0,0, FrontFinKind::Normal, 0, 0},
};

// Species-calibrated 3D lateral thickness ratio (prevents paper-flat squashing on ALL 22 species!)
static inline float thickRatio(unsigned id, float puffAmt) {
    if (isPuffer(id)) return 0.78f + clampf(puffAmt, 0.0f, 1.0f) * 0.18f;
    switch (id) {
        case 14: return 0.90f; // Starlight Jellyfish umbrella dome
        case 16: return 0.86f; // Coral Octopus round mantle
        case 15: return 0.82f; // Sakura Axolotl chubby smiling head
        case 18: return 0.84f; // Yellow Boxfish plump 3D cube
        case 20: return 0.82f; // Smiling Baby Beluga chubby melon
        case 17: return 0.78f; // Baby Sea Turtle domed shell
        case 10: return 0.76f; // Golden Seahorse (never skinny stick!)
        case 21: return 0.76f; // Ice Leafy Seadragon
        case 0:  return 0.72f; // Goldfish
        case 3:  return 0.70f; // Clownfish
        case 9:  return 0.68f; // Discus
        case 11: return 0.68f; // Lionfish
        case 19: return 0.70f; // Tancho Koi
        case 1:  return 0.64f; // Blue Tang
        case 4:  return 0.64f; // Pearl Gourami
        case 8:  return 0.62f; // Angelfish
        default: return 0.62f; // Betta, Guppy, Neon Tetra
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

constexpr int SkinDim = 32;
constexpr int SkinSlotCount = 16;

struct BodySkinCache {
    uint16_t skin[SkinSlotCount][SkinDim * SkinDim];
    bool ready[SkinSlotCount];
};

static BodySkinCache *gSkinCache = nullptr;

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

// Extract spotless, dark-outline-free, eye/mouth/pectoral-fin-inpainted 32x32 hand-drawn crayon skin
// directly from fish_sprites::sprites[id] for any of the 16 bilateral species (32 KB total in OPI PSRAM!).
static void ensureBodySkin(unsigned id) {
    const int slot = skinSlot(id);
    BodySkinCache *cache = getSkinCache();
    if (slot < 0 || !cache || cache->ready[slot] || !FrontSpecs[id].enabled) return;
    cache->ready[slot] = true;
    const auto &spr = fish_sprites::sprites[id];
    const auto &spMeta = species[id];
    const auto &fs = FrontSpecs[id];
    const int sw = int(spr.width), sh = int(spr.height);
    uint16_t *dst = cache->skin[slot];
    const uint16_t fallback = spMeta.body;
    // Preserve intentional bold dark body markings on Clownfish (3), Angelfish (8), Lionfish (11)
    // while keeping Blue Tang (1) front cheeks lush vibrant royal-cobalt without dark mouth-beard artifacts!
    const bool keepInteriorBands = (id == 3 || id == 8 || id == 11);

    for (int tx = 0; tx < SkinDim; ++tx) {
        const float uFrac = (float(tx) + 0.5f) / float(SkinDim);
        const float u = fs.uBody0 + uFrac * (fs.uBody1 - fs.uBody0);
        const int sx = std::max(0, std::min(sw - 1, int(u * float(sw))));
        int yTop = sh, yBot = -1;
        const int minH = (uFrac > 0.12f && uFrac < 0.88f) ? 3 : 2;
        for (int sy = 0; sy < sh; ++sy) {
            const uint32_t px = spr.pixels[sy * sw + sx];
            if ((px & 0xF0000u) < 0xA0000u) continue;
            const int hQ = int((px >> 28) & 15u);
            if (hQ < minH) continue;
            if ((!keepInteriorBands || hQ <= 3) && isDarkOutline(uint16_t(px))) continue;
            if (sy < yTop) yTop = sy;
            if (sy > yBot) yBot = sy;
        }
        if (yBot - yTop < 5) {
            yTop = sh; yBot = -1;
            for (int sy = 0; sy < sh; ++sy) {
                const uint32_t px = spr.pixels[sy * sw + sx];
                if ((px & 0xF0000u) < 0x80000u || isDarkOutline(uint16_t(px))) continue;
                if (sy < yTop) yTop = sy;
                if (sy > yBot) yBot = sy;
            }
        }
        if (yBot > yTop + 6) { yTop += 2; yBot -= 2; }
        if (yBot < yTop) {
            for (int ty = 0; ty < SkinDim; ++ty) dst[ty * SkinDim + tx] = fallback;
            continue;
        }
        const float spanY = float(std::max(1, yBot - yTop));
        for (int ty = 0; ty < SkinDim; ++ty) {
            const float vFrac = (float(ty) + 0.5f) / float(SkinDim);
            int sy = std::max(yTop, std::min(yBot, yTop + int(vFrac * spanY)));
            const float vNorm = float(sy) / float(sh);
            const float edx = u - spMeta.eyeU, edy = vNorm - spMeta.eyeV;
            const float mdx = u - spMeta.mouthU, mdy = vNorm - spMeta.mouthV;
            const float fdx = u - 0.54f, fdy = vNorm - 0.62f;
            int sampleY = sy;
            if ((edx * edx + edy * edy) < 0.024f) {
                const int eyeCy = int(spMeta.eyeV * float(sh));
                sampleY = std::max(yTop, std::min(yBot, sy + (sy <= eyeCy ? -8 : 8)));
            } else if ((mdx * mdx + mdy * mdy) < 0.018f) {
                sampleY = std::max(yTop, std::min(yBot, sy - 6));
            } else if ((isPuffer(id) || id == 18 || id == 20) && (fdx * fdx * 0.9f + fdy * fdy * 1.4f) < 0.018f) {
                sampleY = std::max(yTop, std::min(yBot, sy - 6));
            }
            uint32_t px = spr.pixels[sampleY * sw + sx];
            uint16_t c = uint16_t(px);
            const int hQ = int((px >> 28) & 15u);
            const bool badDark = isDarkOutline(c) && (!keepInteriorBands || hQ <= 3);
            if ((px & 0xF0000u) < 0xA0000u || badDark) {
                const int midY = (yTop + yBot) >> 1;
                const int step = (sampleY < midY) ? 1 : -1;
                bool ok = false;
                for (int k = 1; k <= 10; ++k) {
                    const int ny = std::max(yTop, std::min(yBot, sampleY + step * k));
                    const uint32_t npx = spr.pixels[ny * sw + sx];
                    const bool nBad = isDarkOutline(uint16_t(npx)) && (!keepInteriorBands || int((npx >> 28) & 15u) <= 3);
                    if ((npx & 0xF0000u) >= 0xA0000u && !nBad) {
                        c = uint16_t(npx); ok = true; break;
                    }
                }
                if (!ok) c = (tx > 0) ? dst[ty * SkinDim + (tx - 1)] : fallback;
            }
            dst[ty * SkinDim + tx] = c;
        }
    }
    for (int ty = 0; ty < SkinDim; ++ty) {
        if (!keepInteriorBands) {
            for (int tx = 0; tx < SkinDim; ++tx) {
                if (isDarkOutline(dst[ty * SkinDim + tx])) {
                    dst[ty * SkinDim + tx] = (tx > 0) ? dst[ty * SkinDim + (tx - 1)] : fallback;
                }
            }
        }
        // Always ensure front nose cap (tx = SkinDim-2..SkinDim-1) & rear cap (tx = 0) are spotless pigment!
        if (isDarkOutline(dst[ty * SkinDim + (SkinDim - 2)])) dst[ty * SkinDim + (SkinDim - 2)] = dst[ty * SkinDim + (SkinDim - 3)];
        dst[ty * SkinDim + (SkinDim - 1)] = dst[ty * SkinDim + (SkinDim - 2)];
        if (isDarkOutline(dst[ty * SkinDim + 0])) dst[ty * SkinDim + 0] = dst[ty * SkinDim + 1];
        // Blue Tang (1): keep lower front chin pure vibrant royal cobalt (never pale white beard!)
        if (id == 1 && ty > SkinDim * 3 / 5) {
            for (int tx = SkinDim / 2; tx < SkinDim; ++tx) {
                const uint16_t c = dst[ty * SkinDim + tx];
                if (((c >> 11) & 31u) > 16u && (((c >> 5) & 63u) > 36u)) dst[ty * SkinDim + tx] = fallback;
            }
        }
    }
}

// 14 evenly distributed 3D spherical spine directions for inflated Puffers!
static constexpr float PufferSpineDirs[14][3] = {
    { 0.00f, -1.00f,  0.00f}, { 0.00f,  1.00f,  0.00f},
    { 0.00f,  0.00f,  1.00f}, { 0.00f,  0.00f, -1.00f},
    { 0.56f, -0.62f,  0.55f}, { 0.56f, -0.62f, -0.55f},
    { 0.56f,  0.62f,  0.55f}, { 0.56f,  0.62f, -0.55f},
    {-0.56f, -0.62f,  0.55f}, {-0.56f, -0.62f, -0.55f},
    {-0.56f,  0.62f,  0.55f}, {-0.56f,  0.62f, -0.55f},
    {-0.88f, -0.34f,  0.33f}, {-0.88f,  0.34f, -0.33f},
};

static void drawPufferSpines3D(uint16_t *p, int cx, int cy, float rx, float ry, float puffAmt,
                               float yawRad, float pitchRad, float rollRad, bool frontPass,
                               const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                               const FishLighting *lit) {
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);
    const float reach = 2.6f + puffAmt * 3.4f;
    const uint16_t rawInk = f3Rgb(39, 47, 78);
    const uint16_t rawFill = puffAmt > 1.05f ? f3Rgb(255, 224, 178) : f3Rgb(255, 244, 206);
    uint16_t inkCol = applyTint(rawInk, rMap, gMap, bMap);
    uint16_t fillCol = applyTint(rawFill, rMap, gMap, bMap);
    const unsigned fogA16 = (lit && lit->enabled) ? static_cast<unsigned>(clampf((0.68f - lit->depthZ) * 14.5f, 0.0f, 9.0f)) : 0u;
    if (fogA16 > 0u && lit) {
        blendPixel(inkCol, lit->fogCol, fogA16);
        blendPixel(fillCol, lit->fogCol, fogA16);
    }
    for (int s = 0; s < 14; ++s) {
        const float lx = PufferSpineDirs[s][0], ly = PufferSpineDirs[s][1], lz = PufferSpineDirs[s][2];
        const float px = lx * cpitch + ly * spitch;
        const float py = -lx * spitch + ly * cpitch;
        const float pz = lz;
        const float yx = px * cyaw - pz * syaw;
        const float yy = py;
        const float yz = px * syaw + pz * cyaw;
        const float wx = yx * croll - yy * sroll;
        const float wy = yx * sroll + yy * croll;
        const float wz = yz;

        const bool isFront = (wz >= 0.30f);
        if (isFront != frontPass) continue;

        if (!frontPass) {
            const float radial = sqrtf(wx * wx + wy * wy);
            if (radial < 0.25f) continue;
            const float bx = float(cx) + wx * (rx * 0.85f);
            const float by = float(cy) + wy * (ry * 0.85f);
            const float tx = float(cx) + wx * (rx + reach * radial * 0.92f);
            const float ty = float(cy) + wy * (ry + reach * radial * 0.92f);
            const float nx = -wy / radial, ny = wx / radial;
            const float halfBase = 2.9f + puffAmt * 0.75f;
            triangle(p, {int(bx + nx * halfBase), int(by + ny * halfBase)},
                        {int(bx - nx * halfBase), int(by - ny * halfBase)},
                        {int(tx), int(ty)}, inkCol);
            const float inBase = std::max(1.2f, halfBase - 1.15f);
            const float inTipX = bx + (tx - bx) * 0.76f;
            const float inTipY = by + (ty - by) * 0.76f;
            triangle(p, {int(bx + nx * inBase), int(by + ny * inBase)},
                        {int(bx - nx * inBase), int(by - ny * inBase)},
                        {int(inTipX), int(inTipY)}, fillCol);
        } else {
            if (lx > 0.25f && ly > -0.52f && ly < 0.48f) continue;
            const int bx = cx + int(wx * rx * 0.78f);
            const int by = cy + int(wy * ry * 0.78f);
            const int tx = cx + int(wx * (rx * 0.78f + reach * 0.52f));
            const int ty = cy + int(wy * (ry * 0.78f + reach * 0.52f));
            if (bx < 3 || bx >= W - 3 || by < 28 || by >= H - 3) continue;
            if (lit && lit->enabled) blendEllipse(p, bx, by + 1, 2, 2, lit->shadeCol, 5u);
            const float dx = float(tx - bx), dy = float(ty - by);
            const float dLen = sqrtf(dx * dx + dy * dy);
            if (dLen > 1.2f) {
                const float nx = -dy / dLen, ny = dx / dLen;
                triangle(p, {bx + int(nx * 2.2f), by + int(ny * 2.2f)},
                            {bx - int(nx * 2.2f), by - int(ny * 2.2f)},
                            {tx, ty}, inkCol);
                triangle(p, {bx + int(nx * 1.1f), by + int(ny * 1.1f)},
                            {bx - int(nx * 1.1f), by - int(ny * 1.1f)},
                            {bx + int(dx * 0.78f), by + int(dy * 0.78f)}, fillCol);
            } else {
                blendEllipse(p, bx, by, 2, 2, inkCol, 12u);
                blendEllipse(p, bx, by, 1, 1, fillCol, 15u);
            }
        }
    }
}

// Universal Cute-3D Analytic Ellipsoid / Cube / Sphere Front-to-Rear Renderer for ALL 16 Bilateral Species!
// Guarantees ZERO flat face, ZERO guillotined tail, 100% symmetric adorable chibi eyes/blush/smile,
// flaring paired 3D pectoral fins, species-iconic dorsal/tail accents, and full 3D Fresnel/Phong shading!
__attribute__((noinline))
static bool drawCute3DBody(uint16_t *p, unsigned id, int cx, int cy, float scale,
                           float yawRad, float pitchRad, float rollRad,
                           float phase, float puffAmt, float breathePhase,
                           float chompPulse, float cStart, float hop, bool stuffed, float reaction,
                           EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                           float eatOpen, float chewRem, bool glassPeek,
                           const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                           const FishLighting *lit,
                           int *outHatX = nullptr, int *outHatY = nullptr) {
    const int slot = skinSlot(id);
    BodySkinCache *cache = getSkinCache();
    if (!p || slot < 0 || !cache || !FrontSpecs[id].enabled) return false;
    ensureBodySkin(id);
    const auto &fs = FrontSpecs[id];

    const bool inflatedPuffer = isPuffer(id) && puffAmt > 0.22f;
    const float puffGrow = 1.0f + 0.88f * puffAmt;
    const float puffBounce = puffAmt > 0.02f
        ? (1.0f + 0.048f * std::min(1.2f, puffAmt) * fastSin(phase * (puffAmt > 1.05f ? 7.5f : 3.4f))) : 1.0f;
    float chompX = 1.0f, chompY = 1.0f;
    if (chompPulse > 0.001f) {
        const float cp = clampf(chompPulse / 0.28f, 0.0f, 1.0f);
        const float w = fastSin((1.0f - cp) * 6.2831853f) * cp;
        chompX = 1.0f + 0.07f * w;
        chompY = 1.0f - 0.05f * w;
    }
    float cStartX = 1.0f, cStartY = 1.0f;
    if (cStart > 0.001f) {
        const float w = fastSin((cStart / 0.14f) * 6.2831853f);
        cStartX = 1.0f - 0.06f * w;
        cStartY = 1.0f + 0.04f * w;
    }
    const float breathW = fastSin(breathePhase) * (isPuffer(id) ? 0.030f : 0.018f);
    const float hopLift = hop > 0.01f ? fastSin(hop * 3.1415926f) : 0.0f;
    const int drawY = cy - int(hopLift * 13.0f);

    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    // Smoothly morph ellipsoid width from sleek side-3/4 to authentic front cross-section!
    const float absCy = fabsf(cyaw);
    const float sideElong = inflatedPuffer ? (0.96f + 0.08f * absCy) : (1.0f + 0.34f * absCy * absCy);
    const float baseRx = (inflatedPuffer ? 10.6f : fs.rxBase) * scale * puffGrow * sideElong * (stuffed ? 1.04f : 1.0f);
    const float baseRy = (inflatedPuffer ? 10.6f : fs.ryBase) * scale * puffGrow * (stuffed ? 1.05f : 1.0f);
    const float rx = std::min(29.0f, std::max(4.0f, baseRx * (2.0f - puffBounce) * chompX * cStartX));
    const float ry = std::min(29.0f, std::max(4.0f, baseRy * puffBounce * chompY * cStartY * (1.0f + breathW)));

    const auto rot3D = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
        const float px = lx * cpitch + ly * spitch;
        const float py = -lx * spitch + ly * cpitch;
        const float yx = px * cyaw - lz * syaw;
        const float yz = px * syaw + lz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };

    const bool litOn = (lit != nullptr && lit->enabled);
    const float nightAmt = litOn ? lit->nightAmt : 0.0f;
    const float depthZ = litOn ? lit->depthZ : 0.72f;
    const float rayLit = litOn ? lit->rayLit : 0.25f;
    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.68f - depthZ) * 14.5f, 0.0f, 9.0f)) : 0u;
    const uint16_t fogCol = litOn ? lit->fogCol : f3Rgb(122, 184, 206);

    const uint16_t finColA = applyTint(fs.finColA, rMap, gMap, bMap);
    const uint16_t finColB = applyTint(fs.finColB, rMap, gMap, bMap);
    const uint16_t inkCol = applyTint(f3Rgb(39, 47, 78), rMap, gMap, bMap);
    const uint16_t inkTopCol = litOn && lit->inkRimCol ? lit->inkRimCol
                             : (nightAmt > 0.45f ? f3Rgb(96, 144, 188) : f3Rgb(124, 162, 178));

    const auto tintFin = [&](uint16_t c, bool darkBack) -> uint16_t {
        if (darkBack && litOn) blendPixel(c, lit->shadeCol, 5u);
        if (fogA16 > 0u) blendPixel(c, fogCol, fogA16);
        return c;
    };

    // Species-iconic 3D Tail, Dorsal/Ventral Crest & Paired Pectoral Fins (depth-sorted back vs front!)
    const auto drawSpeciesFins = [&](bool frontSide) {
        const bool isFrontTurn = (syaw >= 0.0f);
        // 1. Caudal Tail Fin (peeks gracefully behind on front turn, sweeps proudly across foreground on rear turn!)
        const bool tailInFront = !isFrontTurn;
        if (tailInFront == frontSide) {
            const float wag = fastSin(phase * (id == 18 ? 4.4f : 2.2f)) * 0.48f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rot3D(-1.12f, 0.0f, wag, wx, wy, wz);
            const int tx = cx + int(wx * rx * 0.92f) + int(wag * rx * 0.42f);
            const int ty = drawY + int(wy * ry * 0.90f);
            uint16_t tA = tintFin(finColA, !frontSide);
            if (fs.finKind == FrontFinKind::GuppyMosaic) {
                // Ethereal swaying rainbow mosaic silk ribbon tail peeking gracefully to the side behind Guppy's shoulders!
                // (NEVER darkened to muddy brown — stays luminous translucent sunset-orange, gold & sky-blue!)
                const uint16_t mOrange = tintFin(f3Rgb(255, 162, 78), false);
                const uint16_t mGold   = tintFin(f3Rgb(255, 224, 114), false);
                const uint16_t mBlue   = tintFin(f3Rgb(108, 186, 252), false);
                const int sideBias = (fastSin(phase * 1.9f) >= 0.0f ? 1 : -1);
                const int swayX = int(fastSin(phase * 1.9f) * 6.5f * scale) + sideBias * int(rx * 0.55f);
                const int swayY = int(fastCos(phase * 1.6f) * 2.2f * scale);
                const int fw = std::max(4, int(rx * 0.92f + 2.2f * scale));
                const int fh = std::max(6, int(ry * 1.24f + 2.5f * scale));
                blendEllipse(p, tx + swayX, ty + swayY, fw + 1, fh + 1, inkCol, 7u);
                blendEllipse(p, tx + swayX, ty + swayY, fw, fh, mOrange, 11u);
                blendEllipse(p, tx + swayX + sideBias * 2, ty + swayY - fh / 3, std::max(2, fw * 2 / 3), std::max(2, fh / 3), mBlue, 12u);
                blendEllipse(p, tx + swayX + sideBias, ty + swayY + fh / 4, std::max(2, fw * 2 / 3), std::max(2, fh / 3), mGold, 12u);
            } else if (fs.finKind == FrontFinKind::VeilSilk) {
                // Graceful swaying translucent silk ribbon tail peeking organically to one side behind shoulders!
                const uint16_t vA = tintFin(finColA, false);
                const uint16_t vB = tintFin(finColB, false);
                const int swayX = int(fastSin(phase * 1.75f) * 6.0f * scale) + int(rx * 0.42f * (fastSin(phase * 1.75f) >= 0.0f ? 1.0f : -1.0f));
                const int fw = std::max(4, int((id == 2 ? rx * 0.98f : rx * 0.78f) + 1.8f * scale));
                const int fh = std::max(5, int((id == 2 ? ry * 1.12f : ry * 0.88f) + 1.8f * scale));
                blendEllipse(p, tx + swayX, ty, fw + 1, fh + 1, inkCol, 7u);
                blendEllipse(p, tx + swayX, ty, fw, fh, vA, 11u);
                blendEllipse(p, tx + swayX, ty - fh / 3, std::max(2, fw * 2 / 3), std::max(2, fh / 2), vB, 11u);
            } else if (fs.finKind == FrontFinKind::BelugaNone) {
                // Smiling Baby Beluga horizontal whale fluke waving up/down gently!
                const int flY = ty + int(fastSin(phase * 1.8f) * 2.5f * scale);
                const int fw = std::max(4, int(rx * 0.72f));
                const int fh = std::max(2, int(2.6f * scale));
                blendEllipse(p, tx, flY, fw + 1, fh + 1, inkCol, frontSide ? 11u : 8u);
                blendEllipse(p, tx, flY, fw, fh, tA, frontSide ? 14u : 12u);
            } else {
                const int tw = std::max(2, int((3.6f + 1.4f * absCy) * scale));
                const int th = std::max(3, int(ry * 0.56f));
                blendEllipse(p, tx, ty, tw + 1, th + 1, inkCol, frontSide ? 11u : 8u);
                blendEllipse(p, tx, ty, tw, th, tA, frontSide ? 14u : 12u);
            }
        }
        // 2. Dorsal & Anal Centerline Crests (drawn behind front dome on front turn so forehead & hats stay crisp!)
        if (!frontSide && fs.finKind != FrontFinKind::BelugaNone && !inflatedPuffer) {
            const float swayD = fastSin(phase * 1.9f) * 2.0f * scale;
            uint16_t dA = tintFin(finColA, false);
            uint16_t dB = tintFin(finColB, false);
            if (fs.finKind == FrontFinKind::TallAngel) {
                // Sleek, soft tapered Angelfish dorsal & anal sails (graceful translucent pearlescent fins!)
                const int sailH = int(7.5f * scale);
                const int baseW = std::max(2, int(2.8f * scale));
                blendEllipse(p, cx + int(swayD * 0.5f), std::max(28, drawY - int(ry) - sailH / 2 + 1), baseW, sailH / 2 + 1, dA, 12u);
                blendEllipse(p, cx - int(swayD * 0.5f), std::min(H - 3, drawY + int(ry) + sailH / 2 - 1), baseW, sailH / 2 + 1, dB, 12u);
                line(p, cx, drawY - int(ry * 0.9f), cx + int(swayD), std::max(27, drawY - int(ry) - sailH), inkCol);
                line(p, cx, drawY + int(ry * 0.9f), cx - int(swayD), std::min(H - 2, drawY + int(ry) + sailH), inkCol);
            } else if (fs.finKind == FrontFinKind::LionSpikes) {
                for (int k = -3; k <= 3; ++k) {
                    const float ang = -1.5708f + float(k) * 0.42f;
                    const float ca = fastCos(ang), sa = fastSin(ang);
                    const int bx = cx + int(ca * rx * 0.85f);
                    const int by = drawY + int(sa * ry * 0.85f);
                    const int tipX = cx + int(ca * (rx + 6.5f * scale));
                    const int tipY = drawY + int(sa * (ry + 6.5f * scale));
                    line(p, bx, by, tipX, tipY, (k & 1) ? dB : dA);
                    if (tipX >= 1 && tipX < W - 1 && tipY >= 27 && tipY < H - 1) p[tipY * W + tipX] = inkCol;
                }
            } else if (fs.finKind == FrontFinKind::VeilSilk || fs.finKind == FrontFinKind::GuppyMosaic) {
                const int dH = int((id == 2 ? 5.0f : 3.6f) * scale);
                const int dW = std::max(2, int((id == 2 ? 3.8f : 2.8f) * scale));
                blendEllipse(p, cx + int(swayD), std::max(28, drawY - int(ry) - dH / 3), dW + 1, dH + 1, inkCol, 8u);
                blendEllipse(p, cx + int(swayD), std::max(28, drawY - int(ry) - dH / 3), dW, dH, dB, 12u);
                if (id == 4) {
                    // Pearl Gourami delicate wispy outward-curving translucent chin feelers (never blocky white legs!)
                    const int fy0 = drawY + int(ry * 0.88f);
                    for (int sgn = -1; sgn <= 1; sgn += 2) {
                        for (int k = 1; k <= 4; ++k) {
                            const int fxW = cx + sgn * (1 + k) + int(swayD * 0.4f);
                            const int fyW = fy0 + k;
                            if (fxW >= 0 && fxW < W && fyW >= 27 && fyW < H) blendPixel(p[fyW * W + fxW], dB, 9u - unsigned(k));
                        }
                    }
                }
            } else if (fs.finKind == FrontFinKind::DiscusRim) {
                blendEllipse(p, cx, std::max(28, drawY - int(ry)), int(3.2f * scale), int(2.6f * scale), dA, 12u);
                blendEllipse(p, cx, std::min(H - 2, drawY + int(ry)), int(3.2f * scale), int(2.6f * scale), dB, 12u);
            } else {
                const int dH = std::max(2, int(3.0f * scale));
                blendEllipse(p, cx + int(swayD * 0.6f), std::max(28, drawY - int(ry) - 1), std::max(2, int(2.5f * scale)), dH, dA, 12u);
            }
        }
        // 3. Paired Left (+Z) & Right (-Z) 3D Pectoral Fins flaring symmetrically outward!
        for (int side = -1; side <= 1; side += 2) {
            const float pFreq = (id == 18 || isPuffer(id)) ? 5.8f : 3.2f;
            const float flap = fastSin(phase * pFreq + (side < 0 ? 1.5f : 0.0f));
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rot3D(0.08f, 0.20f + flap * 0.10f, float(side) * 1.04f, wx, wy, wz);
            if ((wz >= -0.05f) == frontSide) {
                const int fx = cx + int(wx * (rx + fs.pecLen * 0.36f * scale));
                const int fy = drawY + int(wy * ry);
                const int fw = std::max(2, int((fs.pecLen * (0.68f + 0.34f * fabsf(syaw))) * scale));
                const int fh = std::max(1, int(fs.pecH * scale));
                uint16_t fc = tintFin(finColA, wz < 0.0f);
                blendEllipse(p, fx, fy, fw + 1, fh + 1, inkCol, 9u);
                blendEllipse(p, fx, fy, fw, fh, fc, (id == 20 ? 15u : 13u));
                if (fw >= 3 && fy >= 27 && fy < H && fx >= 1 && fx < W - 1) {
                    blendPixel(p[fy * W + fx], tintFin(finColB, false), 10u);
                }
            }
        }
    };

    // 1. Back-hemisphere spines (for inflated Puffers) & far-side fins/crests!
    if (inflatedPuffer) {
        drawPufferSpines3D(p, cx, drawY, rx, ry, puffAmt, yawRad, pitchRad, rollRad, false, rMap, gMap, bMap, lit);
    }
    drawSpeciesFins(false);

    // 2. Smooth Analytic 3D Ellipsoid / Rounded Cube / Sphere Body wrapped in spotless hand-drawn crayon skin!
    const float wLx = litOn ? clampf(lit->lightDirX, -0.70f, 0.70f) : -0.35f;
    const float wLy = -0.84f, wLz = 0.46f;
    const float invL = 1.0f / sqrtf(wLx * wLx + wLy * wLy + wLz * wLz);
    const float Lx = wLx * invL, Ly = wLy * invL, Lz = wLz * invL;
    const float hx = Lx, hy = Ly, hz = Lz + 1.0f;
    const float invH = 1.0f / sqrtf(hx * hx + hy * hy + hz * hz);
    const float Hx = hx * invH, Hy = hy * invH, Hz = hz * invH;

    const bool useClam = litOn && (lit->clamGlow >= lit->sandBounce * 0.85f && lit->clamGlow > 0.05f);
    const float bounceGain = litOn ? clampf(useClam ? (lit->clamGlow * 1.15f) : (lit->sandBounce * 0.95f), 0.0f, 1.0f) : 0.0f;
    const uint32_t rimPack = packRgb565(litOn ? (nightAmt > 0.45f ? f3Rgb(184, 236, 255) : lit->rimCol) : f3Rgb(242, 255, 246));
    const uint32_t specPack = packRgb565(nightAmt > 0.45f ? f3Rgb(234, 250, 255) : f3Rgb(255, 255, 248));
    const uint32_t shadePack = packRgb565(litOn ? lit->shadeCol : f3Rgb(38, 82, 114));
    const uint32_t bouncePack = packRgb565(litOn ? (useClam ? lit->clamCol : lit->sandBounceCol) : f3Rgb(255, 240, 188));
    const uint32_t fogPack = packRgb565(fogCol);
    const uint32_t inkBotPack = packRgb565(inkCol);
    const uint32_t inkTopPack = packRgb565(inkTopCol);

    const float nearPunch = (0.84f + 0.34f * depthZ) * (1.0f - float(fogA16) * 0.045f);
    const float keyGain = (0.84f + rayLit * 0.35f) * nearPunch;
    const float shadeGain = (0.94f + depthZ * 0.20f) * nearPunch;
    const float specGain = (0.86f + rayLit * 0.28f) * nearPunch;

    const uint16_t *skinTex = cache->skin[slot];
    const int iRx = int(ceilf(rx)) + 1;
    const int iRy = int(ceilf(ry)) + 1;
    const float invRx = 1.0f / std::max(1.0f, rx);
    const float invRy = 1.0f / std::max(1.0f, ry);
    const bool isBoxy = (fs.boxyExp > 0.5f);

    for (int dy = -iRy; dy <= iRy; ++dy) {
        const int sy = drawY + dy;
        if (sy < 26 || sy >= H) continue;
        const float ny = float(dy) * invRy;
        const float nyAbs = fabsf(ny);
        const float ny2 = ny * ny;
        if (ny2 > 1.12f) continue;
        uint16_t *dstRow = p + sy * W;
        const int xLim = iRx;
        for (int dx = -xLim; dx <= xLim; ++dx) {
            const int sx = cx + dx;
            if (unsigned(sx) >= unsigned(W)) continue;
            const float nx = float(dx) * invRx;
            // Smooth ellipsoid or Yellow Boxfish rounded cube superellipse!
            const float rShape = isBoxy
                ? (nx * nx * sqrtf(fabsf(nx) + 0.001f) + ny2 * sqrtf(nyAbs + 0.001f)) // |x|^2.5 + |y|^2.5
                : (nx * nx + ny2);
            if (rShape > 1.08f) continue;

            // Soft directional 1px storybook crayon contour right around the curved 3D body!
            if (rShape > 0.87f) {
                const bool topEdge = (ny < -0.18f);
                uint32_t ip = topEdge ? inkTopPack : inkBotPack;
                if (fogA16 > 0u) ip = ((ip * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                const unsigned edgeA = (rShape > 0.99f) ? (topEdge ? 6u : 8u) : (topEdge ? 11u : 14u);
                blendPixel(dstRow[sx], uint16_t(ip | (ip >> 16)), edgeA);
                continue;
            }

            const float nz = sqrtf(std::max(0.001f, 1.0f - std::min(0.995f, rShape)));
            const float ux = nx * croll + ny * sroll;
            const float uy = -nx * sroll + ny * croll;
            const float uz = nz;
            const float lx1 = ux * cyaw + uz * syaw;
            const float ly1 = uy;
            const float lxLoc = lx1 * cpitch - ly1 * spitch;
            const float lyLoc = lx1 * spitch + ly1 * cpitch;

            const int tu = std::max(0, std::min(SkinDim - 1, int((0.50f + 0.44f * lxLoc) * float(SkinDim - 1) + 0.5f)));
            const int tv = std::max(0, std::min(SkinDim - 1, int((0.50f + 0.47f * lyLoc) * float(SkinDim - 1) + 0.5f)));
            uint16_t col = skinTex[tv * SkinDim + tu];
            if (rMap) {
                col = uint16_t((rMap[(col >> 11) & 31u] << 11) |
                               (gMap[(col >> 5) & 63u] << 5) |
                               bMap[col & 31u]);
            }
            uint32_t s = packRgb565(col);

            // Rich, vivid, un-bleached 3D sculptural shading (preserves saturated orange/blue/aqua/lavender pigments!)
            const float ndotl = nx * Lx + ny * Ly + nz * Lz;
            const float fres = (ny < 0.18f) ? ((1.0f - nz) * (1.0f - nz) * clampf(0.40f - ny * 0.65f, 0.0f, 0.85f) * 0.65f) : 0.0f;
            if (ndotl > 0.14f) {
                const unsigned da = std::min(5u, static_cast<unsigned>(clampf((ndotl - 0.14f) * keyGain * 0.62f + fres * 0.72f, 0.0f, 1.0f) * 6.0f));
                if (da > 0u) s = ((s * (16u - da) + rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const unsigned sa = std::min(8u, static_cast<unsigned>(clampf((0.14f - ndotl) * shadeGain * 0.82f, 0.0f, 0.88f) * 8.5f));
                if (sa > 0u) s = ((s * (16u - sa) + shadePack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                if (fres > 0.16f && ny < 0.0f) {
                    const unsigned fa = std::min(4u, static_cast<unsigned>(fres * 5.5f));
                    if (fa > 0u) s = ((s * (16u - fa) + rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (bounceGain > 0.02f && ny > 0.32f) {
                const unsigned ba = std::min(6u, static_cast<unsigned>((ny - 0.32f) * 1.40f * bounceGain * 6.5f));
                if (ba > 0u) s = ((s * (16u - ba) + bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (ny < 0.25f) {
                const float ndoth = nx * Hx + ny * Hy + nz * Hz;
                if (ndoth > 0.84f) {
                    const float sp2 = ndoth * ndoth;
                    const float sp4 = sp2 * sp2;
                    const float sp8 = sp4 * sp4;
                    const unsigned ga = std::min(8u, static_cast<unsigned>(clampf(sp8 * sp8 * 1.65f * specGain, 0.0f, 1.0f) * 8.0f));
                    if (ga > 0u) s = ((s * (16u - ga) + specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }

    // Species signature forehead marking: Tancho Koi (#19) iconic crimson crown spot right on its white 3D forehead!
    if (id == 19) {
        float kx = 0.0f, ky = 0.0f, kz = 0.0f;
        rot3D(0.72f, -0.52f, 0.0f, kx, ky, kz);
        if (kz > 0.15f) {
            const int tx = cx + int(kx * rx * 0.90f), ty = drawY + int(ky * ry * 0.90f);
            uint16_t redCrown = applyTint(f3Rgb(236, 72, 58), rMap, gMap, bMap);
            if (fogA16 > 0u) blendPixel(redCrown, fogCol, fogA16);
            blendEllipse(p, tx, ty, std::max(2, int(2.6f * scale)), std::max(1, int(2.0f * scale)), redCrown, 14u);
        }
    }

    // 3. Adorable 3D Spherical Chibi Face (BOTH glossy chibi eyes, twin rosy cheeks, cute centered snout smile!)
    const uint16_t eyeWhite = applyTint(f3Rgb(255, 254, 248), rMap, gMap, bMap);
    const uint16_t starGold = applyTint(f3Rgb(255, 236, 118), rMap, gMap, bMap);
    const bool mega = puffAmt > 1.05f;
    const uint16_t blushCol = applyTint(mega ? f3Rgb(255, 114, 134) : f3Rgb(255, 146, 168), rMap, gMap, bMap);
    const uint16_t mouthFill = applyTint(f3Rgb(255, 206, 196), rMap, gMap, bMap);
    const int rEye = inflatedPuffer
        ? std::max(2, std::min(4, int(ry * 0.19f + 0.5f)))
        : std::max(1, std::min(3, int(fs.eyeR * scale + 0.35f)));

    for (int side = -1; side <= 1; side += 2) {
        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
        rot3D(0.66f, fs.eyeLat, float(side) * fs.eyeSpreadZ, wx, wy, wz);
        if (wz < 0.08f) continue;
        const int ex = cx + int(wx * rx * 0.94f);
        const int ey = drawY + int(wy * ry * 0.94f);
        if (ex < 3 || ex >= W - 3 || ey < 28 || ey >= H - 3) continue;
        const int erx = std::max(1, int(float(rEye) * clampf(0.48f + wz * 0.62f, 0.48f, 1.05f) + 0.30f));
        const int ery = rEye;

        // Twin glowing rosy cheek blushes right beneath both eyes!
        {
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            rot3D(0.60f, fs.eyeLat + 0.26f, float(side) * (fs.eyeSpreadZ + 0.06f), bxW, byW, bzW);
            if (bzW > 0.10f) {
                const int bx = cx + int(bxW * rx * 0.93f);
                const int by = drawY + int(byW * ry * 0.93f);
                const int brx = std::max(1, int((inflatedPuffer ? (mega ? 4.0f : 3.2f) : (2.2f * scale)) * clampf(0.55f + bzW * 0.55f, 0.55f, 1.0f)));
                const int bry = inflatedPuffer ? (mega ? 3 : 2) : 1;
                const unsigned ba = (inflatedPuffer || rosyBlush || glassPeek || reaction > 0.25f) ? 11u : 7u;
                blendEllipse(p, bx, by, brx, bry, blushCol, ba);
            }
        }

        const bool coralRestingSmile = (id == 13 && !inflatedPuffer && eyeExpr == EyeExpr::Normal);
        if (coralRestingSmile || eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy) {
            const bool happyArc = (coralRestingSmile || eyeExpr == EyeExpr::Happy);
            for (int ox = -erx; ox <= erx; ++ox) {
                const int curve = happyArc ? (std::abs(ox) == erx ? 1 : (ox == 0 ? -1 : 0))
                                : (eyeExpr == EyeExpr::Sleepy) ? (std::abs(ox) == erx ? 0 : 1)
                                : (ox == 0 ? 1 : 0);
                if (ex + ox >= 0 && ex + ox < W && ey + curve >= 27 && ey + curve < H) {
                    p[(ey + curve) * W + (ex + ox)] = inkCol;
                }
            }
        } else if (eyeExpr == EyeExpr::Starry) {
            blendEllipse(p, ex, ey, erx, ery, inkCol, 15u);
            p[ey * W + ex] = eyeWhite;
            if (ex > 0) p[ey * W + ex - 1] = starGold;
            if (ex + 1 < W) p[ey * W + ex + 1] = starGold;
            if (ey > 27) p[(ey - 1) * W + ex] = starGold;
            if (ey + 1 < H) p[(ey + 1) * W + ex] = starGold;
        } else if (inflatedPuffer || eyeExpr == EyeExpr::Surprised) {
            // Big comical wide anime white-sclera surprised eyes for inflated Puffer & startled reactions!
            blendEllipse(p, ex, ey, erx + 1, ery + 1, inkCol, 12u);
            blendEllipse(p, ex, ey, erx, ery, eyeWhite, 15u);
            const int px = ex + int(clampf(float(gazeX), -1.0f, 1.0f));
            const int py = ey + int(clampf(float(gazeY), -1.0f, 1.0f));
            const int prx = std::max(1, erx - 2), pry = std::max(1, ery - 2);
            blendEllipse(p, px, py, prx, pry, inkCol, 15u);
            if (ey - 1 >= 27 && ex - 1 >= 0) p[(ey - 1) * W + (ex - 1)] = eyeWhite;
            if (erx >= 3 && ey - 1 >= 27 && ex >= 0) blendPixel(p[(ey - 1) * W + ex], eyeWhite, 12u);
        } else {
            // Irresistibly cute storybook glossy dark chibi eyes (matches 2D hand-drawn sprites seamlessly!)
            blendEllipse(p, ex, ey, erx, ery, inkCol, 15u);
            // Crisp glossy white top-left catchlight + subtle lower-right sparkle!
            const int hxE = ex - (erx >= 2 ? 1 : 0);
            const int hyE = ey - (ery >= 2 ? 1 : 0);
            if (hxE >= 0 && hxE < W && hyE >= 27 && hyE < H) p[hyE * W + hxE] = eyeWhite;
            if (erx >= 2 && ery >= 2 && ex + 1 < W && ey + 1 < H) blendPixel(p[(ey + 1) * W + (ex + 1)], eyeWhite, 10u);
        }
    }

    // Adorable centered front snout smile / kissy 'o' mouth gliding smoothly across the 3D snout!
    {
        const float mLat = (id == 20) ? 0.24f : 0.16f;
        float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
        rot3D(0.95f, mLat, 0.0f, mxW, myW, mzW);
        if (mzW > 0.08f) {
            const int mx = cx + int(mxW * rx * 0.93f);
            const int my = drawY + int(myW * ry * 0.93f);
            if (mx >= 3 && mx < W - 3 && my >= 28 && my < H - 3) {
                const bool openO = inflatedPuffer || id == 18 || eatOpen > 0.20f ||
                                   (chewRem > 0.02f && fastSin(chewRem * 26.0f) > 0.15f);
                if (openO) {
                    const bool wide = (mega || eatOpen > 0.55f);
                    const int mrx = std::max(1, int((wide ? 2.8f : (inflatedPuffer ? 2.2f : 1.7f)) * clampf(0.55f + mzW * 0.50f, 0.55f, 1.0f) + 0.3f));
                    const int mry = wide ? 3 : (inflatedPuffer ? 2 : 1);
                    ellipse(p, mx, my, mrx, mry, inkCol);
                    if (mrx >= 2 || mry >= 2) ellipse(p, mx, my, std::max(1, mrx - 1), std::max(1, mry - 1), mouthFill);
                    else p[my * W + mx] = mouthFill;
                } else if (id == 20) {
                    // Smiling Baby Beluga iconic wide gentle curved storybook smile!
                    for (int ox = -3; ox <= 3; ++ox) {
                        const int curve = (std::abs(ox) >= 3) ? -1 : (std::abs(ox) <= 1 ? 1 : 0);
                        blendPixel(p[(my + curve) * W + (mx + ox)], inkCol, 14u);
                    }
                } else {
                    // Sweet tiny storybook 'u' / 'w' smile with soft rosy center!
                    blendPixel(p[(my + 1) * W + mx], inkCol, 14u);
                    blendPixel(p[my * W + (mx - 1)], inkCol, 12u);
                    blendPixel(p[my * W + (mx + 1)], inkCol, 12u);
                    if (glassPeek || reaction > 0.25f) blendPixel(p[my * W + mx], mouthFill, 12u);
                }
            }
        }
    }

    // 4. Front-hemisphere fins & front 3D orbiting spines!
    drawSpeciesFins(true);
    if (inflatedPuffer) {
        drawPufferSpines3D(p, cx, drawY, rx, ry, puffAmt, yawRad, pitchRad, rollRad, true, rMap, gMap, bMap, lit);
    }

    // 5. Exact 3D forehead hat anchor right on top of the 3D crown!
    if (outHatX && outHatY) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        rot3D(0.28f, -0.96f, 0.0f, hxW, hyW, hzW);
        *outHatX = cx + int(hxW * rx);
        *outHatY = std::max(9, drawY + int(hyW * ry) - 1);
    }
    return true;
}

// v33.0 True Cute-3D Analytic Baby Sea Turtle Front/3-4/Rear Turnaround Engine!
// Features a high-domed emerald hexagonal-scute carapace, soft buttercup plastron belly,
// wide wing-like rowing front flippers with graceful sea-turtle flight cadence, twin hind paddles,
// and an adorable plump round smiling turtle head with glossy chibi eyes & rosy cheeks! (0 B extra RAM!)
__attribute__((noinline))
static bool drawSeaTurtle3D(uint16_t *p, int cx, int cy, float scale,
                            float yawRad, float pitchRad, float rollRad,
                            float phase, float breathePhase, float hop, bool tucked, float reaction,
                            EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush, bool glassPeek,
                            const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                            const FishLighting *lit,
                            int *outHatX = nullptr, int *outHatY = nullptr) {
    if (!p) return false;
    const bool litOn = (lit != nullptr && lit->enabled);
    const float nightAmt = litOn ? lit->nightAmt : 0.0f;
    const float depthZ = litOn ? lit->depthZ : 0.76f;
    const float rayLit = litOn ? lit->rayLit : 0.30f;
    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.68f - depthZ) * 14.5f, 0.0f, 9.0f)) : 0u;
    const uint16_t fogCol = litOn ? lit->fogCol : f3Rgb(122, 184, 206);

    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    // Graceful asymmetric sea-turtle "underwater flight" cycle:
    // 0.00..0.38: strong downward-sweeping power stroke -> 0.38..0.72: serene coasting glide -> 0.72..1.00: feathered recovery!
    const float rawCyc = phase * 0.145f;
    const float fc = rawCyc - floorf(rawCyc);
    float wingStroke = 0.0f;
    if (fc < 0.38f) {
        wingStroke = fastCos((fc / 0.38f) * 3.1415926f); // +1.0 (up) -> -1.0 (power down)
    } else if (fc < 0.72f) {
        const float u = (fc - 0.38f) / 0.34f;
        wingStroke = -0.82f + 0.36f * u; // serene outstretched glide
    } else {
        const float u = (fc - 0.72f) / 0.28f;
        wingStroke = -0.46f + 1.46f * (0.5f - 0.5f * fastCos(u * 3.1415926f)); // gentle feathered lift
    }
    if (tucked) wingStroke = 0.15f;

    const float tuckScale = tucked ? 0.92f : 1.0f;
    const float breathW = fastSin(breathePhase) * 0.016f;
    const float hopLift = hop > 0.01f ? fastSin(hop * 3.1415926f) : 0.0f;
    const float glideBob = tucked ? 0.0f : (-wingStroke * 1.4f * scale);
    const int drawY = cy - int(hopLift * 12.0f) + int(glideBob);

    const float absCy = fabsf(cyaw);
    const float sideElong = 1.0f + 0.28f * absCy * absCy;
    const float rx = std::min(28.0f, std::max(6.2f, 12.2f * scale * tuckScale * sideElong));
    const float ry = std::min(24.0f, std::max(5.5f, 9.4f * scale * tuckScale * (1.0f + breathW)));

    const auto rot3D = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
        const float px = lx * cpitch + ly * spitch;
        const float py = -lx * spitch + ly * cpitch;
        const float yx = px * cyaw - lz * syaw;
        const float yz = px * syaw + lz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };

    const auto shadeC = [&](uint16_t rawCol, bool backDim) -> uint16_t {
        uint16_t c = applyTint(rawCol, rMap, gMap, bMap);
        if (backDim && litOn) blendPixel(c, lit->shadeCol, 5u);
        if (fogA16 > 0u) blendPixel(c, fogCol, fogA16);
        return c;
    };

    const uint16_t inkCol     = shadeC(f3Rgb(44, 62, 74), false);
    const uint16_t inkTopCol  = litOn && lit->inkRimCol ? lit->inkRimCol
                              : (nightAmt > 0.45f ? f3Rgb(96, 144, 188) : f3Rgb(118, 160, 174));
    const uint16_t skinMint   = shadeC(f3Rgb(168, 222, 152), false);
    const uint16_t skinShade  = shadeC(f3Rgb(116, 178, 126), false);
    const uint16_t skinCream  = shadeC(f3Rgb(226, 242, 188), false);
    const uint16_t spotCol    = shadeC(f3Rgb(104, 166, 116), false);
    const uint16_t eyeWhite   = applyTint(f3Rgb(255, 254, 248), rMap, gMap, bMap);
    const uint16_t starGold   = applyTint(f3Rgb(255, 236, 118), rMap, gMap, bMap);
    const uint16_t blushCol   = applyTint(f3Rgb(255, 148, 168), rMap, gMap, bMap);

    // Helper: gracefully arched wing-like 3D front rowing flipper & petite hind rudder flipper!
    const auto drawFlippers = [&](bool frontSide) {
        // 1. Rear hind paddles + tiny cute stubby tail (behind on front view, visible on rear turn!)
        for (int side = -1; side <= 1; side += 2) {
            const float kick = fastSin(phase * 1.1f + (side < 0 ? 1.6f : 0.0f)) * 0.14f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rot3D(-0.96f, 0.36f + kick, float(side) * 0.56f, wx, wy, wz);
            if ((wz >= 0.0f) != frontSide) continue;
            const int fx = cx + int(wx * rx);
            const int fy = drawY + int(wy * ry);
            const int fw = std::max(2, int(3.2f * scale));
            const int fh = std::max(1, int(2.1f * scale));
            const uint16_t fc = shadeC(f3Rgb(142, 202, 138), wz < 0.0f);
            blendEllipse(p, fx, fy, fw + 1, fh + 1, inkCol, 9u);
            blendEllipse(p, fx, fy, fw, fh, fc, 14u);
        }
        // Tiny stubby rear tail on rear turn
        if ((syaw < 0.0f) == frontSide) {
            float txW = 0.0f, tyW = 0.0f, tzW = 0.0f;
            rot3D(-1.05f, 0.24f, fastSin(phase * 1.6f) * 0.12f, txW, tyW, tzW);
            const int tx = cx + int(txW * rx), ty = drawY + int(tyW * ry);
            blendEllipse(p, tx, ty, std::max(2, int(2.2f * scale)), std::max(1, int(1.6f * scale)), inkCol, 10u);
            blendEllipse(p, tx, ty, std::max(1, int(1.4f * scale)), std::max(1, int(1.0f * scale)), skinMint, 14u);
        }
        // 2. Wide Graceful Outstretched Front Rowing Flippers (4 tapered curved crayon segments!)
        const float spreadMul = tucked ? 0.52f : 1.0f;
        for (int side = -1; side <= 1; side += 2) {
            float shX = 0.0f, shY = 0.0f, shZ = 0.0f;
            rot3D(0.24f, 0.26f, float(side) * 0.86f, shX, shY, shZ);
            if ((shZ >= -0.04f) != frontSide) continue;
            // Wingtip curves gently backward & arches smoothly with wingStroke!
            const float tipLx = 0.14f - (0.34f + wingStroke * 0.16f) * spreadMul;
            const float tipLy = 0.34f - wingStroke * 0.50f * spreadMul;
            const float tipLz = float(side) * (0.86f + 0.98f * spreadMul);
            float tpX = 0.0f, tpY = 0.0f, tpZ = 0.0f;
            rot3D(tipLx, tipLy, tipLz, tpX, tpY, tpZ);
            const float sx0 = float(cx) + shX * rx, sy0 = float(drawY) + shY * ry;
            const float sx1 = float(cx) + tpX * rx, sy1 = float(drawY) + tpY * ry;
            const float archY = -wingStroke * 2.2f * scale * spreadMul;
            const uint16_t fBody = shadeC(f3Rgb(158, 214, 144), shZ < 0.0f);
            const uint16_t fHi   = shadeC(f3Rgb(204, 236, 178), shZ < 0.0f);
            // Ink pass then pastel mint fill pass so segments merge into one silky sweeping sea-turtle wing!
            for (int pass = 0; pass < 2; ++pass) {
                for (int seg = 0; seg < 4; ++seg) {
                    const float u = float(seg) * 0.31f;
                    const float arc = 4.0f * u * (1.0f - u);
                    const int px = int(sx0 + (sx1 - sx0) * u + 0.5f);
                    const int py = int(sy0 + (sy1 - sy0) * u + archY * arc + 0.5f);
                    const float taper = 1.0f - u * 0.48f;
                    const int segRx = std::max(2, int((3.9f * taper + 0.7f * fabsf(syaw)) * scale));
                    const int segRy = std::max(2, int(2.7f * taper * scale));
                    if (pass == 0) {
                        blendEllipse(p, px, py, segRx + 1, segRy + 1, inkCol, 11u);
                    } else {
                        blendEllipse(p, px, py, segRx, segRy, seg == 3 ? fHi : fBody, 15u);
                        if (seg == 1 || seg == 2) {
                            blendEllipse(p, px, py - 1, std::max(1, segRx - 1), 1, fHi, 10u);
                            if (seg == 2 && px >= 1 && px < W - 1 && py + 1 < H) blendPixel(p[(py + 1) * W + px], spotCol, 11u);
                        }
                    }
                }
            }
        }
    };

    // Helper: adorable plump round smiling 3D Baby Sea Turtle head!
    int headHatX = cx, headHatY = std::max(9, drawY - int(ry) - 4);
    float hdWx = 0.0f, hdWy = 0.0f, hdWz = 0.0f;
    rot3D(tucked ? 0.56f : 0.88f, tucked ? -0.02f : -0.22f, 0.0f, hdWx, hdWy, hdWz);
    const bool headInFront = (hdWz >= -0.05f);

    const auto drawTurtleHead = [&]() {
        const int hcx = cx + int(hdWx * rx * 0.92f);
        const int hcy = drawY + int(hdWy * ry * 0.92f);
        const float hRx = std::max(4.4f, (tucked ? 5.6f : 6.6f) * scale);
        const float hRy = std::max(4.1f, (tucked ? 5.1f : 5.9f) * scale);
        headHatX = hcx;
        headHatY = std::max(9, hcy - int(hRy) - 1);

        const int iHRx = int(ceilf(hRx)) + 1;
        const int iHRy = int(ceilf(hRy)) + 1;
        const float invHRx = 1.0f / std::max(1.0f, hRx);
        const float invHRy = 1.0f / std::max(1.0f, hRy);

        const float wLx = litOn ? clampf(lit->lightDirX, -0.70f, 0.70f) : -0.35f;
        const float wLy = -0.84f, wLz = 0.46f;
        const float invL = 1.0f / sqrtf(wLx * wLx + wLy * wLy + wLz * wLz);
        const float Lx = wLx * invL, Ly = wLy * invL, Lz = wLz * invL;
        const uint32_t rimP = packRgb565(litOn ? (nightAmt > 0.45f ? f3Rgb(184, 236, 255) : lit->rimCol) : f3Rgb(242, 255, 244));
        const uint32_t shP  = packRgb565(litOn ? lit->shadeCol : f3Rgb(38, 82, 114));
        const uint32_t fogP = packRgb565(fogCol);

        for (int dy = -iHRy; dy <= iHRy; ++dy) {
            const int sy = hcy + dy;
            if (sy < 26 || sy >= H) continue;
            const float ny = float(dy) * invHRy;
            const float ny2 = ny * ny;
            if (ny2 > 1.12f) continue;
            uint16_t *dstRow = p + sy * W;
            for (int dx = -iHRx; dx <= iHRx; ++dx) {
                const int sx = hcx + dx;
                if (unsigned(sx) >= unsigned(W)) continue;
                const float nx = float(dx) * invHRx;
                const float r2 = nx * nx + ny2;
                if (r2 > 1.08f) continue;
                if (r2 > 0.84f) {
                    const uint16_t ec = (ny < -0.20f) ? inkTopCol : inkCol;
                    blendPixel(dstRow[sx], ec, r2 > 0.98f ? 8u : 13u);
                    continue;
                }
                const float nz = sqrtf(std::max(0.001f, 1.0f - std::min(0.99f, r2)));
                uint16_t base = (ny > 0.34f) ? skinCream : ((ny < -0.45f) ? skinShade : skinMint);
                uint32_t s = packRgb565(base);
                const float ndotl = nx * Lx + ny * Ly + nz * Lz;
                if (ndotl > 0.16f) {
                    const unsigned da = std::min(5u, static_cast<unsigned>(clampf((ndotl - 0.16f) * 5.2f, 0.0f, 5.0f)));
                    if (da > 0u) s = ((s * (16u - da) + rimP * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
                } else {
                    const unsigned sa = std::min(6u, static_cast<unsigned>(clampf((0.16f - ndotl) * 5.8f, 0.0f, 6.0f)));
                    if (sa > 0u) s = ((s * (16u - sa) + shP * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
                if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogP * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[sx] = uint16_t(s | (s >> 16));
            }
        }
        // Adorable twin glossy chibi eyes, rosy cheeks & sweet smiling turtle beak (when head faces forward!)
        if (hdWz > 0.08f) {
            const int rEye = std::max(1, std::min(3, int(2.15f * scale + 0.30f)));
            for (int side = -1; side <= 1; side += 2) {
                float exW = 0.0f, eyW = 0.0f, ezW = 0.0f;
                rot3D(0.64f, -0.14f, float(side) * 0.62f, exW, eyW, ezW);
                if (ezW < 0.06f) continue;
                const int ex = hcx + int(exW * hRx * 0.92f);
                const int ey = hcy + int(eyW * hRy * 0.90f);
                if (ex < 2 || ex >= W - 2 || ey < 27 || ey >= H - 2) continue;
                const int erx = std::max(1, int(float(rEye) * clampf(0.55f + ezW * 0.50f, 0.55f, 1.0f) + 0.25f));
                // Rosy coral-pink cheek right below eye!
                const int by = ey + rEye + 1;
                if (by < H - 1) blendEllipse(p, ex + side, by, std::max(1, int(1.8f * scale)), 1, blushCol, (rosyBlush || glassPeek || reaction > 0.25f) ? 11u : 8u);
                if (eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy) {
                    const bool happyArc = (eyeExpr == EyeExpr::Happy);
                    for (int ox = -erx; ox <= erx; ++ox) {
                        const int curve = happyArc ? (std::abs(ox) == erx ? 1 : (ox == 0 ? -1 : 0)) : (ox == 0 ? 1 : 0);
                        if (ex + ox >= 0 && ex + ox < W && ey + curve >= 27 && ey + curve < H) p[(ey + curve) * W + (ex + ox)] = inkCol;
                    }
                } else if (eyeExpr == EyeExpr::Starry) {
                    blendEllipse(p, ex, ey, erx, rEye, inkCol, 15u);
                    p[ey * W + ex] = eyeWhite;
                    if (ex > 0) p[ey * W + ex - 1] = starGold;
                    if (ex + 1 < W) p[ey * W + ex + 1] = starGold;
                } else {
                    blendEllipse(p, ex, ey, erx, rEye, inkCol, 15u);
                    const int hxE = ex - (erx >= 2 ? 1 : 0), hyE = ey - (rEye >= 2 ? 1 : 0);
                    if (hxE >= 0 && hxE < W && hyE >= 27 && hyE < H) p[hyE * W + hxE] = eyeWhite;
                    if (gazeX != 0 && gazeY != 0) {} // keep signature clean
                }
            }
            // Sweet curved storybook baby-turtle smile!
            float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
            rot3D(0.95f, 0.22f, 0.0f, mxW, myW, mzW);
            if (mzW > 0.12f) {
                const int mx = hcx + int(mxW * hRx * 0.88f);
                const int my = hcy + int(myW * hRy * 0.88f);
                if (mx >= 2 && mx < W - 2 && my >= 27 && my < H - 2) {
                    blendPixel(p[(my + 1) * W + mx], inkCol, 14u);
                    blendPixel(p[my * W + (mx - 1)], inkCol, 13u);
                    blendPixel(p[my * W + (mx + 1)], inkCol, 13u);
                }
            }
        }
    };

    // 1. Far-hemisphere flippers & rear head (if viewing turtle from behind!)
    drawFlippers(false);
    if (!headInFront) drawTurtleHead();

    // 2. High-Domed 3D Emerald Hexagonal-Scute Carapace & Creamy Plastron Belly!
    const float wLx = litOn ? clampf(lit->lightDirX, -0.70f, 0.70f) : -0.35f;
    const float wLy = -0.84f, wLz = 0.46f;
    const float invL = 1.0f / sqrtf(wLx * wLx + wLy * wLy + wLz * wLz);
    const float Lx = wLx * invL, Ly = wLy * invL, Lz = wLz * invL;
    const float hx = Lx, hy = Ly, hz = Lz + 1.0f;
    const float invH = 1.0f / sqrtf(hx * hx + hy * hy + hz * hz);
    const float Hx = hx * invH, Hy = hy * invH, Hz = hz * invH;

    const bool useClam = litOn && (lit->clamGlow >= lit->sandBounce * 0.85f && lit->clamGlow > 0.05f);
    const float bounceGain = litOn ? clampf(useClam ? (lit->clamGlow * 1.15f) : (lit->sandBounce * 0.95f), 0.0f, 1.0f) : 0.0f;
    const uint32_t rimPack    = packRgb565(litOn ? (nightAmt > 0.45f ? f3Rgb(184, 236, 255) : lit->rimCol) : f3Rgb(242, 255, 246));
    const uint32_t specPack   = packRgb565(nightAmt > 0.45f ? f3Rgb(234, 250, 255) : f3Rgb(255, 255, 248));
    const uint32_t shadePack  = packRgb565(litOn ? lit->shadeCol : f3Rgb(38, 82, 114));
    const uint32_t bouncePack = packRgb565(litOn ? (useClam ? lit->clamCol : lit->sandBounceCol) : f3Rgb(255, 240, 188));
    const uint32_t fogPack    = packRgb565(fogCol);
    const uint32_t inkBotPack = packRgb565(inkCol);
    const uint32_t inkTopPack = packRgb565(inkTopCol);

    const uint16_t shellBase  = applyTint(f3Rgb(126, 198, 138), rMap, gMap, bMap);
    const uint16_t shellCrown = applyTint(f3Rgb(162, 222, 156), rMap, gMap, bMap);
    const uint16_t shellSeam  = applyTint(f3Rgb(206, 238, 182), rMap, gMap, bMap);
    const uint16_t shellRim   = applyTint(f3Rgb(104, 170, 120), rMap, gMap, bMap);
    const uint16_t plastronC  = applyTint(f3Rgb(236, 242, 196), rMap, gMap, bMap);

    const float nearPunch = (0.86f + 0.34f * depthZ) * (1.0f - float(fogA16) * 0.045f);
    const float keyGain   = (0.88f + rayLit * 0.36f) * nearPunch;
    const float shadeGain = (0.94f + depthZ * 0.20f) * nearPunch;
    const float specGain  = (1.02f + rayLit * 0.32f) * nearPunch;

    const int iRx = int(ceilf(rx)) + 1;
    const int iRy = int(ceilf(ry)) + 1;
    const float invRx = 1.0f / std::max(1.0f, rx);
    const float invRy = 1.0f / std::max(1.0f, ry);

    for (int dy = -iRy; dy <= iRy; ++dy) {
        const int sy = drawY + dy;
        if (sy < 26 || sy >= H) continue;
        const float nyRaw = float(dy) * invRy;
        // Asymmetric domed shell silhouette: round arched carapace above, gently flat plastron below!
        const float ny = (nyRaw > 0.22f) ? (0.22f + (nyRaw - 0.22f) * 1.32f) : nyRaw;
        const float ny2 = ny * ny;
        if (ny2 > 1.12f) continue;
        uint16_t *dstRow = p + sy * W;
        for (int dx = -iRx; dx <= iRx; ++dx) {
            const int sx = cx + dx;
            if (unsigned(sx) >= unsigned(W)) continue;
            const float nx = float(dx) * invRx;
            const float rShape = nx * nx + ny2;
            if (rShape > 1.08f) continue;

            if (rShape > 0.87f) {
                const bool topEdge = (ny < -0.18f);
                uint32_t ip = topEdge ? inkTopPack : inkBotPack;
                if (fogA16 > 0u) ip = ((ip * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                const unsigned edgeA = (rShape > 0.99f) ? (topEdge ? 6u : 8u) : (topEdge ? 11u : 14u);
                blendPixel(dstRow[sx], uint16_t(ip | (ip >> 16)), edgeA);
                continue;
            }
            const float nz = sqrtf(std::max(0.001f, 1.0f - std::min(0.995f, rShape)));
            // Rotate surface normal into local shell space so hexagonal emerald scutes genuinely orbit as turtle turns!
            const float ux = nx * croll + ny * sroll;
            const float uy = -nx * sroll + ny * croll;
            const float lxLoc = ux * cyaw + nz * syaw;
            const float lzLoc = -ux * syaw + nz * cyaw;

            uint16_t col = shellBase;
            if (uy > 0.34f) {
                col = plastronC; // Soft creamy buttercup plastron belly
            } else if (uy > 0.16f) {
                col = shellRim;  // Crisp marginal carapace lip separating dome from belly!
            } else {
                // Procedural storybook hexagonal turtle scutes rotating smoothly around the 3D dome!
                const float su3 = lxLoc * 2.35f;
                const float sv3 = lzLoc * 2.15f;
                const float hA = fabsf(fastSin(su3 * 3.14159f));
                const float hB = fabsf(fastSin((su3 * 0.5f + sv3 * 0.866f) * 3.14159f));
                const float hC = fabsf(fastSin((su3 * 0.5f - sv3 * 0.866f) * 3.14159f));
                const float seam = std::min(hA, std::min(hB, hC));
                if (seam < 0.17f) col = shellSeam;
                else if (uy < -0.32f && seam > 0.45f) col = shellCrown;
                else col = shellBase;
            }

            uint32_t s = packRgb565(col);
            const float ndotl = nx * Lx + ny * Ly + nz * Lz;
            const float fres = (ny < 0.15f) ? ((1.0f - nz) * (1.0f - nz) * clampf(0.45f - ny * 0.65f, 0.0f, 0.90f) * 0.72f) : 0.0f;
            if (ndotl > 0.14f) {
                const unsigned da = std::min(5u, static_cast<unsigned>(clampf((ndotl - 0.14f) * keyGain * 0.65f + fres * 0.75f, 0.0f, 1.0f) * 6.0f));
                if (da > 0u) s = ((s * (16u - da) + rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const unsigned sa = std::min(8u, static_cast<unsigned>(clampf((0.14f - ndotl) * shadeGain * 0.82f, 0.0f, 0.88f) * 8.5f));
                if (sa > 0u) s = ((s * (16u - sa) + shadePack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                if (fres > 0.15f && ny < 0.0f) {
                    const unsigned fa = std::min(4u, static_cast<unsigned>(fres * 5.5f));
                    if (fa > 0u) s = ((s * (16u - fa) + rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (bounceGain > 0.02f && ny > 0.25f) {
                const unsigned ba = std::min(6u, static_cast<unsigned>((ny - 0.25f) * 1.40f * bounceGain * 6.5f));
                if (ba > 0u) s = ((s * (16u - ba) + bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (ny < 0.20f) {
                const float ndoth = nx * Hx + ny * Hy + nz * Hz;
                if (ndoth > 0.82f) {
                    const float sp2 = ndoth * ndoth, sp4 = sp2 * sp2, sp8 = sp4 * sp4;
                    const unsigned ga = std::min(9u, static_cast<unsigned>(clampf(sp8 * sp8 * 1.85f * specGain, 0.0f, 1.0f) * 9.0f));
                    if (ga > 0u) s = ((s * (16u - ga) + specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }

    // 3. Front-hemisphere wing flippers & adorable smiling turtle head in front of shell collar!
    drawFlippers(true);
    if (headInFront) drawTurtleHead();

    if (outHatX && outHatY) {
        *outHatX = headHatX;
        *outHatY = headHatY;
    }
    return true;
}

} // namespace fish3d
