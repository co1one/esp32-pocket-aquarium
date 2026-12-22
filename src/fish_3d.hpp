#pragma once
// Cute-3D Volumetric Fish Helpers & 100% Spherical 3D Puffed Puffer Engine (v31.1)
// Preserves 100% of our hand-drawn 44x44 crayon sprites & adorable details across all 22 species,
// while providing species-calibrated 3D ellipsoid plumpness, 14 real 3D orbiting crayon spines,
// and a mathematically round (ZERO flat-face!) 3D spherical inflated Puffer using real hand-drawn skin!

namespace fish3d {

// Species-calibrated 3D lateral thickness ratio (prevents paper-flat squashing on turns; puffed puffers stay 0.96 round!)
static inline float thickRatio(unsigned id, float puffAmt) {
    if (isPuffer(id)) return 0.78f + clampf(puffAmt, 0.0f, 1.0f) * 0.18f; // 0.78 resting -> 0.96 true 3D sphere when puffed!
    switch (id) {
        case 14: return 0.88f; // Starlight Jellyfish umbrella dome
        case 18: return 0.82f; // Yellow Boxfish plump rounded 3D cube
        case 20: return 0.80f; // Smiling Baby Beluga chubby melon torso
        case 0:  return 0.72f; // Goldfish chubby belly
        case 3:  return 0.70f; // Clownfish plump oval
        case 9:  return 0.68f; // Discus sculpted disc
        case 11: return 0.68f; // Lionfish full torso
        case 16: return 0.72f; // Coral Octopus round mantle
        case 17: return 0.72f; // Baby Sea Turtle domed shell
        case 19: return 0.70f; // Tancho Kohaku Koi muscular torso
        case 1:  return 0.64f; // Blue Tang
        case 4:  return 0.64f; // Pearl Gourami
        case 8:  return 0.62f; // Angelfish
        case 15: return 0.66f; // Sakura Axolotl
        default: return 0.60f; // Betta, Guppy, Neon Tetra, Seahorse, Leafy Seadragon
    }
}

static constexpr uint16_t f3Rgb(int r, int g, int b) {
    return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

static inline bool isDarkOutline(uint16_t c) {
    // Reject dark crayon contour/eye/fin ink (r<13, g<26, b<17 in 5/6/5) so puffer skin stays velvety clean!
    return ((c >> 11) < 13u && ((c >> 5) & 63u) < 26u && (c & 31u) < 17u);
}

static inline int pufferSlot(unsigned id) {
    return (id == 6) ? 0 : (id == 12) ? 1 : (id == 13) ? 2 : -1;
}

constexpr int SkinDim = 32;

struct PufferSkinCache {
    uint16_t skin[3][SkinDim * SkinDim];
    bool ready[3];
};

static PufferSkinCache *gPufCache = nullptr;

static PufferSkinCache *getPufferCache() {
    if (__builtin_expect(gPufCache != nullptr, 1)) return gPufCache;
#ifdef ARDUINO
    gPufCache = static_cast<PufferSkinCache *>(heap_caps_calloc(1, sizeof(PufferSkinCache), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!gPufCache) gPufCache = static_cast<PufferSkinCache *>(calloc(1, sizeof(PufferSkinCache)));
#else
    static PufferSkinCache hostCache{};
    gPufCache = &hostCache;
#endif
    return gPufCache;
}

// Extract clean, ink-free, eye-inpainted 32x32 hand-drawn Puffer skin (spots, coral stripes, creamy belly!)
// directly from fish_sprites::sprites[6 / 12 / 13] so the inflated 3D sphere stays 100% true to our crayon art!
static void ensurePufferSkin(unsigned id) {
    const int slot = pufferSlot(id);
    PufferSkinCache *cache = getPufferCache();
    if (slot < 0 || !cache || cache->ready[slot]) return;
    cache->ready[slot] = true;
    const auto &spr = fish_sprites::sprites[id];
    const auto &spMeta = species[id];
    const int sw = int(spr.width), sh = int(spr.height);
    uint16_t *dst = cache->skin[slot];
    const uint16_t fallback = spMeta.body;

    // Sample interior solid torso columns (u in [0.28..0.88]) with clean ink/eye/mouth/fin removal!
    for (int tx = 0; tx < SkinDim; ++tx) {
        const float uFrac = (float(tx) + 0.5f) / float(SkinDim);
        const float u = 0.28f + uFrac * 0.60f;
        const int sx = std::max(0, std::min(sw - 1, int(u * float(sw))));
        int yTop = sh, yBot = -1;
        for (int sy = 0; sy < sh; ++sy) {
            const uint32_t px = spr.pixels[sy * sw + sx];
            if ((px & 0xF0000u) < 0xA0000u) continue;
            const int hQ = int((px >> 28) & 15u);
            if (hQ < 3 || isDarkOutline(uint16_t(px))) continue;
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
        if (yBot > yTop + 6) { yTop += 2; yBot -= 2; } // Step cleanly inside dorsal/belly contour ink!
        if (yBot < yTop) {
            for (int ty = 0; ty < SkinDim; ++ty) dst[ty * SkinDim + tx] = fallback;
            continue;
        }
        const float spanY = float(std::max(1, yBot - yTop));
        for (int ty = 0; ty < SkinDim; ++ty) {
            const float vFrac = (float(ty) + 0.5f) / float(SkinDim);
            int sy = std::max(yTop, std::min(yBot, yTop + int(vFrac * spanY)));
            const float vNorm = float(sy) / float(sh);
            // Generously mask baked 2D side eye, side mouth, AND side pectoral fin crease -> spotless crayon skin!
            const float edx = u - spMeta.eyeU, edy = vNorm - spMeta.eyeV;
            const float mdx = u - spMeta.mouthU, mdy = vNorm - spMeta.mouthV;
            const float fdx = u - 0.52f, fdy = vNorm - 0.62f;
            int sampleY = sy;
            if ((edx * edx + edy * edy) < 0.024f) {
                const int eyeCy = int(spMeta.eyeV * float(sh));
                sampleY = std::max(yTop, std::min(yBot, sy + (sy <= eyeCy ? -8 : 8)));
            } else if ((mdx * mdx + mdy * mdy) < 0.018f) {
                sampleY = std::max(yTop, std::min(yBot, sy - 6));
            } else if ((fdx * fdx * 0.9f + fdy * fdy * 1.4f) < 0.018f) {
                sampleY = std::max(yTop, std::min(yBot, sy - 6));
            }
            uint32_t px = spr.pixels[sampleY * sw + sx];
            uint16_t c = uint16_t(px);
            if ((px & 0xF0000u) < 0xA0000u || isDarkOutline(c)) {
                const int midY = (yTop + yBot) >> 1;
                const int step = (sampleY < midY) ? 1 : -1;
                bool ok = false;
                for (int k = 1; k <= 10; ++k) {
                    const int ny = std::max(yTop, std::min(yBot, sampleY + step * k));
                    const uint32_t npx = spr.pixels[ny * sw + sx];
                    if ((npx & 0xF0000u) >= 0xA0000u && !isDarkOutline(uint16_t(npx))) {
                        c = uint16_t(npx); ok = true; break;
                    }
                }
                if (!ok) c = (tx > 0) ? dst[ty * SkinDim + (tx - 1)] : fallback;
            }
            dst[ty * SkinDim + tx] = c;
        }
    }
    // Second pass: replace any remaining isolated dark specks & smooth snout/rear caps cleanly!
    for (int ty = 0; ty < SkinDim; ++ty) {
        for (int tx = 0; tx < SkinDim; ++tx) {
            if (isDarkOutline(dst[ty * SkinDim + tx])) {
                dst[ty * SkinDim + tx] = (tx > 0) ? dst[ty * SkinDim + (tx - 1)] : fallback;
            }
        }
        dst[ty * SkinDim + (SkinDim - 1)] = dst[ty * SkinDim + (SkinDim - 2)];
        dst[ty * SkinDim + 0] = dst[ty * SkinDim + 1];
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
        // Rotate by R_roll * R_yaw * R_pitch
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
            // Chubby rounded mochi-style crayon rim spines (warm cream-gold triangle inside crisp soft crayon outline!)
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
            // Lush inner cream-gold fill triangle so spines look plump & adorable instead of thin black needles!
            const float inBase = std::max(1.2f, halfBase - 1.15f);
            const float inTipX = bx + (tx - bx) * 0.76f;
            const float inTipY = by + (ty - by) * 0.76f;
            triangle(p, {int(bx + nx * inBase), int(by + ny * inBase)},
                        {int(bx - nx * inBase), int(by - ny * inBase)},
                        {int(inTipX), int(inTipY)}, fillCol);
        } else {
            // Front hemisphere cute chubby belly nub spines (keep central face zone completely clear!)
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

// 100% Mathematically Round, ZERO-Flat-Face 3D Spherical Inflated Puffer Renderer!
// Textured directly from our hand-drawn 44x44 crayon Puffer art, with twin chibi eyes, twin rosy cheeks,
// cute centered 'o' mouth, symmetric flapping fins, and 14 3D orbiting spines across ALL 360 deg turns!
__attribute__((noinline))
static bool drawPuffedPufferSphere3D(uint16_t *p, unsigned id, int cx, int cy, float scale,
                                     float yawRad, float pitchRad, float rollRad,
                                     float phase, float puffAmt, float breathePhase,
                                     float chompPulse, float cStart, float hop, bool stuffed,
                                     EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                                     float eatOpen, float chewRem, bool glassPeek,
                                     const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                     const FishLighting *lit,
                                     int *outHatX = nullptr, int *outHatY = nullptr) {
    const int slot = pufferSlot(id);
    PufferSkinCache *cache = getPufferCache();
    if (!p || slot < 0 || !cache) return false;
    ensurePufferSkin(id);

    const float puffGrow = 1.0f + 0.88f * puffAmt;
    const float puffBounce = 1.0f + 0.048f * std::min(1.2f, puffAmt) * fastSin(phase * (puffAmt > 1.05f ? 7.5f : 3.4f));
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
    const float breathW = fastSin(breathePhase) * 0.032f;
    const float hopLift = hop > 0.01f ? fastSin(hop * 3.1415926f) : 0.0f;
    const int drawY = cy - int(hopLift * 13.0f);

    // Mathematically round chubby sphere: width stays >= 96% of height at EVERY 360-deg angle!
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);
    const float baseR = 10.6f * scale * puffGrow * (stuffed ? 1.05f : 1.0f);
    const float roundX = 0.96f + 0.08f * fabsf(cyaw); // 1.04 side -> 0.96 dead-on front: ALWAYS chubby & round!
    const float rx = std::min(29.0f, baseR * roundX * (2.0f - puffBounce) * chompX * cStartX);
    const float ry = std::min(29.0f, baseR * puffBounce * chompY * cStartY * (1.0f + breathW));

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
    const float depthZ = litOn ? lit->depthZ : 0.65f;
    const float rayLit = litOn ? lit->rayLit : 0.0f;
    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.68f - depthZ) * 14.5f, 0.0f, 9.0f)) : 0u;
    const uint16_t fogCol = litOn ? lit->fogCol : f3Rgb(122, 184, 206);

    const uint16_t finBase = applyTint(species[id].fins, rMap, gMap, bMap);
    const uint16_t inkCol = applyTint(f3Rgb(39, 47, 78), rMap, gMap, bMap);
    const uint16_t inkTopCol = litOn && lit->inkRimCol ? lit->inkRimCol
                             : (nightAmt > 0.45f ? f3Rgb(96, 144, 188) : f3Rgb(124, 162, 178));

    // Helper: draw cute translucent fluttering pectoral fin OR tail fin!
    const auto drawWingFin = [&](bool frontSide) {
        // 1. Cute tiny fluttering tail fin at rear (-X)
        {
            const float wag = fastSin(phase * 4.2f) * 0.24f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rot3D(-1.02f, 0.02f, wag, wx, wy, wz);
            if ((wz >= 0.0f) == frontSide) {
                const int tx = cx + int(wx * rx);
                const int ty = drawY + int(wy * ry);
                const int tw = std::max(2, int((3.8f + 1.4f * fabsf(cyaw)) * scale));
                const int th = std::max(2, int(4.4f * scale));
                uint16_t tc = finBase;
                if (wz < 0.0f && litOn) blendPixel(tc, lit->shadeCol, 5u);
                if (fogA16 > 0u) blendPixel(tc, fogCol, fogA16);
                blendEllipse(p, tx, ty, tw + 1, th + 1, inkCol, 9u);
                blendEllipse(p, tx, ty, tw, th, tc, 14u);
            }
        }
        // 2. Paired left (+Z) & right (-Z) adorable tiny side wing-fins!
        for (int side = -1; side <= 1; side += 2) {
            const float flap = fastSin(phase * 5.6f + (side < 0 ? 1.6f : 0.0f));
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rot3D(0.06f, 0.16f + flap * 0.08f, float(side) * 1.03f, wx, wy, wz);
            if ((wz >= 0.0f) == frontSide) {
                const int fx = cx + int(wx * rx);
                const int fy = drawY + int(wy * ry);
                const int fw = std::max(2, int((3.6f + fabsf(syaw) * 1.5f) * scale));
                const int fh = std::max(2, int(2.6f * scale));
                uint16_t fc = finBase;
                if (wz < 0.0f && litOn) blendPixel(fc, lit->shadeCol, 6u);
                if (fogA16 > 0u) blendPixel(fc, fogCol, fogA16);
                blendEllipse(p, fx, fy, fw + 1, fh + 1, inkCol, 8u);
                blendEllipse(p, fx, fy, fw, fh, fc, 14u);
            }
        }
    };

    // 1. Back-hemisphere 3D spines + far-side fluttering fins/tail!
    drawPufferSpines3D(p, cx, drawY, rx, ry, puffAmt, yawRad, pitchRad, rollRad, false, rMap, gMap, bMap, lit);
    drawWingFin(false);

    // 2. 100% Analytically Round 3D Sphere textured from our hand-drawn crayon Puffer skin!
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

    for (int dy = -iRy; dy <= iRy; ++dy) {
        const int sy = drawY + dy;
        if (sy < 26 || sy >= H) continue;
        const float ny = float(dy) * invRy;
        const float ny2 = ny * ny;
        if (ny2 > 1.08f) continue;
        uint16_t *dstRow = p + sy * W;
        const float maxNx = sqrtf(std::max(0.0f, 1.08f - ny2));
        const int xLim = std::min(iRx, int(ceilf(maxNx * rx)));
        for (int dx = -xLim; dx <= xLim; ++dx) {
            const int sx = cx + dx;
            if (unsigned(sx) >= unsigned(W)) continue;
            const float nx = float(dx) * invRx;
            const float r2 = nx * nx + ny2;
            if (r2 > 1.08f) continue;

            // Soft directional 1px storybook crayon contour right around the smooth round sphere!
            if (r2 > 0.87f) {
                const bool topEdge = (ny < -0.18f);
                uint32_t ip = topEdge ? inkTopPack : inkBotPack;
                if (fogA16 > 0u) ip = ((ip * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                const unsigned edgeA = (r2 > 0.99f) ? (topEdge ? 6u : 8u) : (topEdge ? 11u : 14u);
                blendPixel(dstRow[sx], uint16_t(ip | (ip >> 16)), edgeA);
                continue;
            }

            const float nz = sqrtf(std::max(0.001f, 1.0f - r2));
            // Inverse rotate world normal (nx, ny, nz) by R_pitch^T * R_yaw^T * R_roll^T into fish-local frame!
            const float ux = nx * croll + ny * sroll;
            const float uy = -nx * sroll + ny * croll;
            const float uz = nz;
            const float lx1 = ux * cyaw + uz * syaw;
            const float ly1 = uy;
            const float lxLoc = lx1 * cpitch - ly1 * spitch;
            const float lyLoc = lx1 * spitch + ly1 * cpitch;

            // Seamless spherical latitude/longitude UV lookup into hand-drawn 32x32 crayon Puffer skin!
            const int tu = std::max(0, std::min(SkinDim - 1, int((0.50f + 0.44f * lxLoc) * float(SkinDim - 1) + 0.5f)));
            const int tv = std::max(0, std::min(SkinDim - 1, int((0.50f + 0.47f * lyLoc) * float(SkinDim - 1) + 0.5f)));
            uint16_t col = skinTex[tv * SkinDim + tu];
            if (rMap) {
                col = uint16_t((rMap[(col >> 11) & 31u] << 11) |
                               (gMap[(col >> 5) & 63u] << 5) |
                               bMap[col & 31u]);
            }
            uint32_t s = packRgb565(col);

            // True 3D spherical Phong + Fresnel upper rim + velvety belly shadow + warm sand bounce!
            const float ndotl = nx * Lx + ny * Ly + nz * Lz;
            const float fres = (ny < 0.22f) ? ((1.0f - nz) * (1.0f - nz) * clampf(0.45f - ny * 0.70f, 0.0f, 0.90f) * 0.72f) : 0.0f;
            if (ndotl > 0.08f) {
                const unsigned da = std::min(10u, static_cast<unsigned>(clampf((ndotl - 0.08f) * keyGain + fres, 0.0f, 1.0f) * 10.0f));
                if (da > 0u) s = ((s * (16u - da) + rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
            } else {
                const unsigned sa = std::min(10u, static_cast<unsigned>(clampf((0.08f - ndotl) * shadeGain, 0.0f, 0.94f) * 9.5f));
                if (sa > 0u) s = ((s * (16u - sa) + shadePack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                if (fres > 0.14f && ny < 0.0f) {
                    const unsigned fa = std::min(5u, static_cast<unsigned>(fres * 7.0f));
                    if (fa > 0u) s = ((s * (16u - fa) + rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (bounceGain > 0.02f && ny > 0.30f) {
                const unsigned ba = std::min(7u, static_cast<unsigned>((ny - 0.30f) * 1.45f * bounceGain * 7.5f));
                if (ba > 0u) s = ((s * (16u - ba) + bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
            if (ny < 0.32f) {
                const float ndoth = nx * Hx + ny * Hy + nz * Hz;
                if (ndoth > 0.72f) {
                    const float sp2 = ndoth * ndoth;
                    const float sp4 = sp2 * sp2;
                    const float sp8 = sp4 * sp4;
                    const unsigned ga = std::min(11u, static_cast<unsigned>(clampf(sp8 * sp4 * 1.55f * specGain, 0.0f, 1.0f) * 11.0f));
                    if (ga > 0u) s = ((s * (16u - ga) + specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
            }
            if (fogA16 > 0u) s = ((s * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[sx] = uint16_t(s | (s >> 16));
        }
    }

    // 3. Adorable 3D Spherical Chibi Face (BOTH eyes, twin rosy cheeks, cute centered 'o' mouth — ALWAYS round & cute!)
    const uint16_t eyeWhite = applyTint(f3Rgb(255, 254, 248), rMap, gMap, bMap);
    const uint16_t starGold = applyTint(f3Rgb(255, 236, 118), rMap, gMap, bMap);
    const bool mega = puffAmt > 1.05f;
    const uint16_t blushCol = applyTint(mega ? f3Rgb(255, 114, 134) : f3Rgb(252, 152, 165), rMap, gMap, bMap);
    const uint16_t mouthFill = applyTint(f3Rgb(255, 212, 198), rMap, gMap, bMap);
    const int rEye = std::max(2, std::min(4, int(ry * 0.19f + 0.5f)));

    for (int side = -1; side <= 1; side += 2) {
        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
        rot3D(0.66f, -0.14f, float(side) * 0.58f, wx, wy, wz);
        if (wz < 0.06f) continue; // Eye rotated cleanly behind the 3D sphere!
        const int ex = cx + int(wx * rx * 0.96f);
        const int ey = drawY + int(wy * ry * 0.96f);
        if (ex < 3 || ex >= W - 3 || ey < 28 || ey >= H - 3) continue;
        const int erx = std::max(1, int(float(rEye) * clampf(0.45f + wz * 0.65f, 0.45f, 1.05f) + 0.35f));
        const int ery = rEye;

        // Twin glowing rosy cheeks right below each eye!
        {
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            rot3D(0.60f, 0.14f, float(side) * 0.64f, bxW, byW, bzW);
            if (bzW > 0.08f) {
                const int bx = cx + int(bxW * rx * 0.95f);
                const int by = drawY + int(byW * ry * 0.95f);
                const int brx = std::max(2, int((mega ? 4.2f : 3.4f) * clampf(0.55f + bzW * 0.55f, 0.55f, 1.0f)));
                blendEllipse(p, bx, by, brx, mega ? 3 : 2, blushCol, (mega || rosyBlush || glassPeek) ? 12u : 10u);
            }
        }

        if (eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy) {
            for (int ox = -erx; ox <= erx; ++ox) {
                const int curve = (eyeExpr == EyeExpr::Happy) ? (std::abs(ox) == erx ? 1 : (ox == 0 ? -1 : 0))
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
        } else {
            // Adorable big wide kawaii anime puffed-puffer eyes (clean white sclera ring + crisp dark pupil + bright sparkle!)
            blendEllipse(p, ex, ey, erx + 1, ery + 1, inkCol, 12u);
            blendEllipse(p, ex, ey, erx, ery, eyeWhite, 15u);
            const int px = ex + int(clampf(float(gazeX), -1.0f, 1.0f));
            const int py = ey + int(clampf(float(gazeY), -1.0f, 1.0f));
            const int prx = std::max(1, erx - 2), pry = std::max(1, ery - 2);
            blendEllipse(p, px, py, prx, pry, inkCol, 15u);
            if (ey - 1 >= 27 && ex - 1 >= 0) p[(ey - 1) * W + (ex - 1)] = eyeWhite;
            if (erx >= 3 && ey - 1 >= 27 && ex >= 0) blendPixel(p[(ey - 1) * W + ex], eyeWhite, 12u);
        }
    }

    // Adorable centered round Puffer 'O' mouth gliding smoothly across the spherical front snout!
    {
        float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
        rot3D(0.95f, 0.14f, 0.0f, mxW, myW, mzW);
        if (mzW > 0.04f) {
            const int mx = cx + int(mxW * rx * 0.94f);
            const int my = drawY + int(myW * ry * 0.94f);
            if (mx >= 3 && mx < W - 3 && my >= 28 && my < H - 3) {
                const bool openWide = (mega || eatOpen > 0.25f || (chewRem > 0.02f && fastSin(chewRem * 26.0f) > 0.15f));
                const int mrx = std::max(1, int((openWide ? 3.0f : 2.3f) * clampf(0.55f + mzW * 0.50f, 0.55f, 1.0f) + 0.3f));
                const int mry = openWide ? 3 : 2;
                ellipse(p, mx, my, mrx, mry, inkCol);
                ellipse(p, mx, my, std::max(1, mrx - 1), std::max(1, mry - 1), mouthFill);
            }
        }
    }

    // 4. Front-hemisphere fluttering fins + front 3D orbiting belly spines!
    drawWingFin(true);
    drawPufferSpines3D(p, cx, drawY, rx, ry, puffAmt, yawRad, pitchRad, rollRad, true, rMap, gMap, bMap, lit);

    // 5. Exact 3D forehead hat anchor right on top of the round Puffer crown!
    if (outHatX && outHatY) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        rot3D(0.28f, -0.96f, 0.0f, hxW, hyW, hzW);
        *outHatX = cx + int(hxW * rx);
        *outHatY = drawY + int(hyW * ry) - 1;
    }
    return true;
}

} // namespace fish3d
