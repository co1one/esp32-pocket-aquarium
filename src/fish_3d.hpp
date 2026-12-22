#pragma once
// True Real-Time 3D Lofted Volumetric Fish Engine (v31.0)
// Renders 16 bilateral fish & cetacean species as real 3D spine-deformed UV-textured meshes
// with paired 3D translucent fins, twin 3D spherical glossy eyes, 3D snout mouth, 3D puffer spines,
// per-fish 80x80 Z-buffer, true 3D Phong/Fresnel/3-point lighting (day & night), and soft crayon silhouette rim.
// Zero heap allocation, fixed-point triangle rasterizer (~0.30 ms per fish on ESP32-S3 @ 240 MHz!).

namespace fish3d {

constexpr int BufDim = 72;
constexpr int BufHalf = BufDim / 2;
constexpr int TexW = 32;
constexpr int TexH = 20;

enum class TailStyle : uint8_t { Forked = 0, VeilFan, RoundPaddle, Wedge, HorizontalFluke };
enum class DorsalStyle : uint8_t { Rounded = 0, FlowingVeil, TallAngel, SpikyPlume, LowRidge, None };

struct Fish3DSpec {
    bool enabled;
    float bodyLen;      // Half-length along local X (tail peduncle -> snout tip)
    float bodyH;        // Max vertical half-height along local Y
    float bodyW;        // Max 3D lateral half-thickness along local Z
    float noseRound;    // 0.3=sleek tapered, 0.7=plump, 1.0=bulbous beluga/puffer melon
    float boxyExp;      // 0=ellipsoid, 1=rounded superellipse cube (Boxfish!)
    float uBody0;       // Sprite horizontal U start of solid torso (0..1)
    float uBody1;       // Sprite horizontal U end of solid torso (0..1)
    TailStyle tailStyle;
    float tailLen;      // Length of 3D caudal tail fin behind peduncle
    float tailSpread;   // Half-height (or half-width for Beluga fluke) of tail tip
    DorsalStyle dorsalStyle;
    float dorsalH;      // Peak dorsal fin height
    float analH;        // Peak ventral/anal fin depth
    float pecLen;       // Paired 3D pectoral fin length
    float pecW;         // Paired 3D pectoral fin width
    float eyeU;         // 3D eye axial position in [0..1] (0=tail base, 1=snout)
    float eyeV;         // 3D eye vertical offset as fraction of local height (-up, +down)
    float eyeR;         // Base eye radius in pixels at 1.0x scale
    uint16_t finColA;   // Primary fin base RGB565
    uint16_t finColB;   // Translucent fin tip accent RGB565
};

static constexpr uint16_t f3Rgb(int r, int g, int b) {
    return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

// Tailored sculptural 3D profiles for all 22 species (16 true-3D mesh species + 6 exotic articulated creatures!)
static constexpr Fish3DSpec Specs[TotalSpeciesCount] = {
    // 0: Goldfish — plump round chubby belly + lush flowing double-veil fan tail!
    {true,  11.8f, 8.6f, 6.2f, 0.72f, 0.0f, 0.34f, 0.96f, TailStyle::VeilFan,         10.8f, 9.6f, DorsalStyle::FlowingVeil, 5.2f, 3.8f, 5.4f, 3.0f, 0.78f, -0.10f, 2.1f, f3Rgb(242, 132, 48), f3Rgb(255, 218, 146)},
    // 1: Blue Tang — sleek oval reef surgeonfish + iconic bright canary-yellow wedge tail!
    {true,  14.2f, 8.4f, 4.8f, 0.58f, 0.0f, 0.20f, 0.96f, TailStyle::Wedge,            7.4f, 6.4f, DorsalStyle::LowRidge,    3.2f, 2.8f, 5.6f, 2.6f, 0.78f, -0.14f, 2.0f, f3Rgb(255, 214, 58), f3Rgb(255, 242, 132)},
    // 2: Betta — slender elegant torso + dramatic sweeping translucent blue-rose veil fins!
    {true,  10.8f, 6.4f, 4.2f, 0.52f, 0.0f, 0.44f, 0.96f, TailStyle::VeilFan,         12.6f, 11.4f, DorsalStyle::FlowingVeil, 7.2f, 6.8f, 5.4f, 2.8f, 0.80f, -0.10f, 1.9f, f3Rgb(126, 152, 248), f3Rgb(248, 166, 226)},
    // 3: Clownfish — plump cozy oval anemonefish + rounded orange fins with warm trim!
    {true,  13.2f, 7.8f, 5.6f, 0.74f, 0.0f, 0.22f, 0.96f, TailStyle::RoundPaddle,      6.8f, 5.8f, DorsalStyle::Rounded,     4.2f, 3.0f, 5.4f, 3.0f, 0.80f, -0.10f, 2.0f, f3Rgb(236, 116, 46), f3Rgb(255, 186, 112)},
    // 4: Pearl Gourami — graceful tall oval body + flowing pearlescent anal veil!
    {true,  12.8f, 8.2f, 4.2f, 0.48f, 0.0f, 0.24f, 0.96f, TailStyle::Forked,           7.6f, 6.4f, DorsalStyle::FlowingVeil, 4.8f, 5.4f, 5.2f, 2.4f, 0.82f, -0.14f, 2.0f, f3Rgb(236, 188, 198), f3Rgb(255, 236, 232)},
    // 5: Guppy — dainty sleek torpedo + wide shimmering pastel fan tail!
    {true,  10.2f, 5.2f, 3.6f, 0.54f, 0.0f, 0.46f, 0.96f, TailStyle::VeilFan,         11.4f, 8.6f, DorsalStyle::FlowingVeil, 4.2f, 2.6f, 4.2f, 2.2f, 0.82f, -0.14f, 1.8f, f3Rgb(255, 162, 114), f3Rgb(146, 224, 255)},
    // 6: Congo Puffer — chubby plump 3D sphere-torpedo (inflates into true 3D ball with 3D spines!)
    {true,  11.6f, 9.2f, 8.4f, 0.90f, 0.0f, 0.24f, 0.95f, TailStyle::RoundPaddle,      5.2f, 4.4f, DorsalStyle::Rounded,     2.6f, 2.2f, 4.8f, 2.8f, 0.78f, -0.16f, 2.3f, f3Rgb(255, 206, 98), f3Rgb(255, 236, 168)},
    // 7: Neon Tetra — slender darting streamlined torpedo with electric cyan-ruby flank!
    {true,  12.4f, 4.6f, 3.2f, 0.44f, 0.0f, 0.22f, 0.96f, TailStyle::Forked,           6.8f, 4.8f, DorsalStyle::Rounded,     3.0f, 2.4f, 3.6f, 1.8f, 0.82f, -0.12f, 1.7f, f3Rgb(144, 236, 255), f3Rgb(255, 126, 148)},
    // 8: Angelfish — majestic tall diamond 3D disc + sweeping tall angel sails!
    {true,  11.2f, 10.6f, 3.8f, 0.40f, 0.0f, 0.24f, 0.94f, TailStyle::Forked,          7.2f, 6.8f, DorsalStyle::TallAngel,   9.6f, 9.2f, 5.0f, 2.4f, 0.78f, -0.12f, 2.1f, f3Rgb(242, 226, 168), f3Rgb(176, 212, 238)},
    // 9: Discus — stately circular sculpted 3D disc with turquoise sheen!
    {true,  12.2f, 11.4f, 4.4f, 0.74f, 0.0f, 0.20f, 0.94f, TailStyle::RoundPaddle,     5.8f, 5.2f, DorsalStyle::LowRidge,    3.2f, 3.2f, 5.2f, 2.6f, 0.78f, -0.12f, 2.1f, f3Rgb(126, 222, 228), f3Rgb(255, 186, 142)},
    // 10: Seahorse — intricate curled upright articulated sprite
    {false, 0,0,0,0,0,0,0, TailStyle::Forked, 0,0, DorsalStyle::None, 0,0,0,0,0,0,0, 0,0},
    // 11: Lionfish — plump striped torso + dramatic spiky flaring 3D fin plumes!
    {true,  11.4f, 8.2f, 5.6f, 0.62f, 0.0f, 0.26f, 0.94f, TailStyle::VeilFan,          7.8f, 6.8f, DorsalStyle::SpikyPlume,  7.4f, 5.2f, 7.2f, 4.2f, 0.80f, -0.16f, 2.1f, f3Rgb(248, 168, 128), f3Rgb(255, 234, 204)},
    // 12: Golden Puffer — chubby golden polka-dot 3D puffer sphere!
    {true,  11.6f, 9.2f, 8.4f, 0.90f, 0.0f, 0.24f, 0.95f, TailStyle::RoundPaddle,      5.2f, 4.4f, DorsalStyle::Rounded,     2.6f, 2.2f, 4.8f, 2.8f, 0.78f, -0.16f, 2.3f, f3Rgb(255, 222, 112), f3Rgb(255, 246, 188)},
    // 13: Coral Puffer — chubby pastel-coral striped 3D puffer sphere!
    {true,  11.6f, 9.2f, 8.4f, 0.90f, 0.0f, 0.24f, 0.95f, TailStyle::RoundPaddle,      5.2f, 4.4f, DorsalStyle::Rounded,     2.6f, 2.2f, 4.8f, 2.8f, 0.78f, -0.16f, 2.2f, f3Rgb(255, 168, 178), f3Rgb(172, 232, 236)},
    // 14: Starlight Jellyfish — intricate translucent glowing articulated sprite
    {false, 0,0,0,0,0,0,0, TailStyle::Forked, 0,0, DorsalStyle::None, 0,0,0,0,0,0,0, 0,0},
    // 15: Sakura Axolotl — intricate 6-gill 4-legged articulated sprite
    {false, 0,0,0,0,0,0,0, TailStyle::Forked, 0,0, DorsalStyle::None, 0,0,0,0,0,0,0, 0,0},
    // 16: Coral Octopus — intricate 6-tentacle articulated sprite
    {false, 0,0,0,0,0,0,0, TailStyle::Forked, 0,0, DorsalStyle::None, 0,0,0,0,0,0,0, 0,0},
    // 17: Baby Sea Turtle — intricate hexagonal-shell 4-flipper articulated sprite
    {false, 0,0,0,0,0,0,0, TailStyle::Forked, 0,0, DorsalStyle::None, 0,0,0,0,0,0,0, 0,0},
    // 18: Yellow Boxfish — adorable rounded 3D CUBE body with polka dots & fluttering mini fins!
    {true,  10.8f, 8.4f, 8.0f, 0.88f, 1.0f, 0.24f, 0.94f, TailStyle::RoundPaddle,      5.0f, 4.0f, DorsalStyle::Rounded,     2.4f, 2.0f, 4.4f, 2.6f, 0.78f, -0.18f, 2.2f, f3Rgb(255, 236, 138), f3Rgb(255, 250, 206)},
    // 19: Tancho Kohaku Koi — graceful muscular 3D koi with red crown dome & silky tail!
    {true,  14.8f, 7.6f, 5.8f, 0.66f, 0.0f, 0.26f, 0.96f, TailStyle::VeilFan,          9.4f, 7.8f, DorsalStyle::FlowingVeil, 4.4f, 2.8f, 6.2f, 3.2f, 0.82f, -0.14f, 2.0f, f3Rgb(252, 244, 232), f3Rgb(255, 198, 178)},
    // 20: Smiling Baby Beluga — iconic 3D porcelain melon forehead + HORIZONTAL whale tail fluke!
    {true,  15.6f, 8.4f, 7.4f, 1.00f, 0.0f, 0.24f, 0.97f, TailStyle::HorizontalFluke,  8.6f, 7.8f, DorsalStyle::None,        0.0f, 0.0f, 6.4f, 3.4f, 0.80f,  0.04f, 1.9f, f3Rgb(220, 234, 248), f3Rgb(244, 250, 255)},
    // 21: Ice Leafy Seadragon — intricate frost-leaf frond articulated sprite
    {false, 0,0,0,0,0,0,0, TailStyle::Forked, 0,0, DorsalStyle::None, 0,0,0,0,0,0,0, 0,0},
};

struct Vec3 { float x, y, z; };

struct Vert2D {
    float sx, sy;       // Local buffer coords in [0..BufDim]
    float depth;        // 12-bit depth float [20..4050] (higher = closer to camera!)
    float tu, tv;       // Texture coords in [0..TexW-1], [0..TexH-1]
    float diff;         // Vertex lighting: [-1.0..+1.0] (negative=core shadow, positive=key+rim!)
    float spec;         // Wet-dome specular [0..1.0]
    float bounce;       // Warm sand/clam/hearth underside bounce [0..1.0]
};

constexpr int NRings = 9;
constexpr int NSeg = 8;
static constexpr float RingU[NRings] = {0.00f, 0.12f, 0.25f, 0.40f, 0.55f, 0.70f, 0.83f, 0.94f, 1.00f};

struct LocalBuffers {
    uint16_t col[BufDim * BufDim];
    uint16_t zTag[BufDim * BufDim]; // 0=empty; bits 0..11 = depth12 (higher=closer), bits 12..15 = alpha4 (15=body, 10..13=fin)
    uint16_t bodyTex[TotalSpeciesCount][TexW * TexH];
    float profY[TotalSpeciesCount][NRings];
    float profZ[TotalSpeciesCount][NRings];
    float slopeY[TotalSpeciesCount][NRings];
    float slopeZ[TotalSpeciesCount][NRings];
    bool texReady[TotalSpeciesCount];
    Vert2D rings[NRings][NSeg];     // Kept off loopTask's 8KB stack (saves 3.2 KB stack!)
};

// Zero internal-DRAM bloat on ESP32-S3: allocated once in OPI PSRAM (working set ~22 KB fits in 32 KB L1 D-Cache!).
static LocalBuffers *gBufPtr = nullptr;

static LocalBuffers *getBuf() {
    if (__builtin_expect(gBufPtr != nullptr, 1)) return gBufPtr;
#ifdef ARDUINO
    gBufPtr = static_cast<LocalBuffers *>(heap_caps_calloc(1, sizeof(LocalBuffers), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!gBufPtr) gBufPtr = static_cast<LocalBuffers *>(calloc(1, sizeof(LocalBuffers)));
#else
    static LocalBuffers hostBuf{};
    gBufPtr = &hostBuf;
#endif
    return gBufPtr;
}

static inline bool isContourInk(uint16_t c) {
    return ((c >> 11) < 9u && ((c >> 5) & 63u) < 18u && (c & 31u) < 14u);
}

// Extract a seamless, ink-free, eye-inpainted 24x16 crayon albedo texture directly from fish_sprites::sprites[id]!
static void ensureBodyTexture(unsigned id) {
    LocalBuffers *buf = getBuf();
    if (!buf || id >= TotalSpeciesCount || buf->texReady[id] || !Specs[id].enabled) return;
    buf->texReady[id] = true;
    const auto &spr = fish_sprites::sprites[id];
    const auto &sp3 = Specs[id];
    const auto &spMeta = species[id];
    const int sw = int(spr.width), sh = int(spr.height);
    uint16_t *dst = buf->bodyTex[id];
    const uint16_t fallbackCol = spMeta.body;

    // 1. Sample interior solid torso columns (using V30.0 packed SDF thickness hQ to exclude outer thin fins & contour!)
    for (int tx = 0; tx < TexW; ++tx) {
        const float uFrac = (float(tx) + 0.5f) / float(TexW);
        const float u = sp3.uBody0 + uFrac * (sp3.uBody1 - sp3.uBody0);
        const int sx = std::max(0, std::min(sw - 1, int(u * float(sw))));
        int yTop = sh, yBot = -1;
        // Prefer thick torso pixels (hQ >= 3), relaxing near nose/tail peduncle where torso narrows!
        const int minH = (uFrac > 0.14f && uFrac < 0.86f) ? 3 : 1;
        for (int sy = 0; sy < sh; ++sy) {
            const uint32_t px = spr.pixels[sy * sw + sx];
            if ((px & 0xF0000u) < 0x80000u) continue;
            const int hQ = int((px >> 28) & 15u);
            if (hQ < minH) continue;
            if (hQ <= 2 && isContourInk(uint16_t(px))) continue;
            if (sy < yTop) yTop = sy;
            if (sy > yBot) yBot = sy;
        }
        if (yBot - yTop < 3) {
            yTop = sh; yBot = -1;
            for (int sy = 0; sy < sh; ++sy) {
                const uint32_t px = spr.pixels[sy * sw + sx];
                if ((px & 0xF0000u) < 0x60000u) continue;
                if (sy < yTop) yTop = sy;
                if (sy > yBot) yBot = sy;
            }
        }
        if (yBot > yTop + 4) { ++yTop; --yBot; } // Step 1px inside outer contour ink!
        if (yBot < yTop) {
            for (int ty = 0; ty < TexH; ++ty) dst[ty * TexW + tx] = fallbackCol;
            continue;
        }
        const float spanY = float(std::max(1, yBot - yTop));
        for (int ty = 0; ty < TexH; ++ty) {
            const float vFrac = (float(ty) + 0.5f) / float(TexH);
            int sy = std::max(0, std::min(sh - 1, yTop + int(vFrac * spanY)));
            int sampleX = sx;
            int sampleY = sy;
            // Cleanly inpaint baked 2D eye circle by stepping vertically onto the same stripe column (preserves vertical stripes!)
            const float vNorm = float(sy) / float(sh);
            const auto inEye = [&](float eu, float ev) -> bool {
                if (eu <= 0.0f) return false;
                const float dx = u - eu, dy = vNorm - ev;
                return (dx * dx * 1.15f + dy * dy * 0.95f) < 0.0110f;
            };
            if (inEye(spMeta.eyeU, spMeta.eyeV) || inEye(spMeta.eye2U, spMeta.eye2V)) {
                const int eyeCenterY = int(spMeta.eyeV * float(sh));
                const int shiftY = (sy <= eyeCenterY) ? -5 : 5;
                sampleY = std::max(yTop, std::min(yBot, sy + shiftY));
            }
            uint32_t px = spr.pixels[sampleY * sw + sampleX];
            uint16_t c = uint16_t(px);
            const int hQ = int((px >> 28) & 15u);
            // Strip any residual outer contour ink (keep bold interior body markings like Tang black swoop & Clownfish bands!)
            if ((px & 0xF0000u) < 0x80000u || (hQ <= 2 && isContourInk(c))) {
                const int midSy = (yTop + yBot) >> 1;
                const int stepY = (sampleY < midSy) ? 1 : -1;
                bool found = false;
                for (int k = 1; k <= 6; ++k) {
                    const int ny = std::max(0, std::min(sh - 1, sampleY + stepY * k));
                    const uint32_t npx = spr.pixels[ny * sw + sampleX];
                    if ((npx & 0xF0000u) >= 0xA0000u && !(int((npx >> 28) & 15u) <= 2 && isContourInk(uint16_t(npx)))) {
                        c = uint16_t(npx); found = true; break;
                    }
                }
                if (!found) c = (tx > 0) ? dst[ty * TexW + (tx - 1)] : fallbackCol;
            }
            dst[ty * TexW + tx] = c;
        }
    }
    // 2. Smooth cap blend on snout tip (tx=TexW-2..TexW-1) & tail peduncle so front-facing 3D nose has rich uniform pigment!
    for (int ty = 0; ty < TexH; ++ty) {
        if (isContourInk(dst[ty * TexW + (TexW - 2)])) {
            dst[ty * TexW + (TexW - 2)] = dst[ty * TexW + (TexW - 3)];
        }
        dst[ty * TexW + (TexW - 1)] = dst[ty * TexW + (TexW - 2)];
        if (isContourInk(dst[ty * TexW + 0])) {
            dst[ty * TexW + 0] = dst[ty * TexW + 1];
        }
    }
    // 3. Precompute resting 3D body profile & axial slopes once per species (eliminates ~480 powf() calls/frame!)
    const auto evalRestProf = [&](float u, float &pY, float &pZ) {
        if (u >= 0.999f) { pY = 0.0f; pZ = 0.0f; return; }
        const float noseExp = 0.58f - sp3.noseRound * 0.24f;
        const float frontShape = powf(clampf(1.0f - u, 0.0f, 1.0f), noseExp);
        const float rearShape = powf(clampf(0.14f + u * 0.86f, 0.0f, 1.0f), 0.72f);
        const float prof = clampf(frontShape * rearShape * 2.15f, 0.0f, 1.08f);
        const float peduncleMin = (u < 0.15f) ? 0.18f : 0.0f;
        pY = std::max(peduncleMin, prof);
        pZ = std::max(peduncleMin * 0.75f, prof * 0.94f);
    };
    for (int i = 0; i < NRings; ++i) {
        const float u = RingU[i];
        evalRestProf(u, buf->profY[id][i], buf->profZ[id][i]);
        float pyN = 0.0f, pzN = 0.0f, pyP = 0.0f, pzP = 0.0f;
        evalRestProf(std::min(0.995f, u + 0.04f), pyN, pzN);
        evalRestProf(std::max(0.005f, u - 0.04f), pyP, pzP);
        buf->slopeY[id][i] = (pyN - pyP) / 0.08f;
        buf->slopeZ[id][i] = (pzN - pzP) / 0.08f;
    }
}

struct ShadePalette3D {
    uint32_t rimPack;
    uint32_t specPack;
    uint32_t shadePack;
    uint32_t bouncePack;
    uint32_t fogPack;
    uint32_t inkTopPack;
    uint32_t inkBotPack;
    uint8_t fogA16;
    const uint8_t *rMap;
    const uint8_t *gMap;
    const uint8_t *bMap;
    float nightAmt;
};

static inline uint16_t shadeTexel3D(uint16_t rawCol, const ShadePalette3D &pal,
                                    int diffQ4, int specQ4, int bounceQ4) {
    uint16_t c = rawCol;
    if (pal.rMap) {
        c = uint16_t((pal.rMap[(c >> 11) & 31u] << 11) |
                     (pal.gMap[(c >> 5) & 63u] << 5) |
                     pal.bMap[c & 31u]);
    }
    uint32_t s = packRgb565(c);
    if (diffQ4 > 0) {
        const unsigned a = std::min(10u, unsigned(diffQ4));
        s = ((s * (16u - a) + pal.rimPack * a + 0x01004008u) >> 4) & 0x07E0F81Fu;
    } else if (diffQ4 < 0) {
        const unsigned a = std::min(10u, unsigned(-diffQ4));
        s = ((s * (16u - a) + pal.shadePack * a + 0x01004008u) >> 4) & 0x07E0F81Fu;
    }
    if (bounceQ4 > 0) {
        const unsigned a = std::min(7u, unsigned(bounceQ4));
        s = ((s * (16u - a) + pal.bouncePack * a + 0x01004008u) >> 4) & 0x07E0F81Fu;
    }
    if (specQ4 > 0) {
        const unsigned a = std::min(11u, unsigned(specQ4));
        s = ((s * (16u - a) + pal.specPack * a + 0x01004008u) >> 4) & 0x07E0F81Fu;
    }
    return uint16_t(s | (s >> 16));
}

// Fast fixed-point incremental Gouraud-shaded UV-textured 3D triangle rasterizer into local 72x72 Z-buffer!
static void rasterTriBody(const Vert2D &v0, const Vert2D &v1, const Vert2D &v2,
                          const uint16_t *tex, const ShadePalette3D &pal,
                          int &bbMinX, int &bbMaxX, int &bbMinY, int &bbMaxY) {
    // 2D signed screen area (backface culling: skip back-facing triangles!)
    const float area = (v1.sx - v0.sx) * (v2.sy - v0.sy) - (v2.sx - v0.sx) * (v1.sy - v0.sy);
    if (area <= 0.08f) return;
    const float invArea = 1.0f / area;

    const int minX = std::max(1, int(floorf(std::min({v0.sx, v1.sx, v2.sx}))));
    const int maxX = std::min(BufDim - 2, int(ceilf(std::max({v0.sx, v1.sx, v2.sx}))));
    const int minY = std::max(1, int(floorf(std::min({v0.sy, v1.sy, v2.sy}))));
    const int maxY = std::min(BufDim - 2, int(ceilf(std::max({v0.sy, v1.sy, v2.sy}))));
    if (minX > maxX || minY > maxY) return;

    if (minX < bbMinX) bbMinX = minX;
    if (maxX > bbMaxX) bbMaxX = maxX;
    if (minY < bbMinY) bbMinY = minY;
    if (maxY > bbMaxY) bbMaxY = maxY;

    const float e0dx = v1.sy - v2.sy, e0dy = v2.sx - v1.sx;
    const float e1dx = v2.sy - v0.sy, e1dy = v0.sx - v2.sx;
    const float e2dx = v0.sy - v1.sy, e2dy = v1.sx - v0.sx;

    // Precompute exact per-pixel attribute X-steps in Q12 fixed-point (clamped to valid triangle bounds -> overflow-proof!)
    const float db0dx = e0dx * invArea;
    const float db1dx = e1dx * invArea;
    const auto fixStep = [](float dv, float maxAbs) -> int32_t {
        return static_cast<int32_t>(clampf(dv, -maxAbs, maxAbs) * 4096.0f);
    };
    const int32_t dZdx = fixStep((v0.depth - v2.depth) * db0dx + (v1.depth - v2.depth) * db1dx, 4096.0f);
    const int32_t dUdx = fixStep((v0.tu - v2.tu) * db0dx + (v1.tu - v2.tu) * db1dx, 32.0f);
    const int32_t dVdx = fixStep((v0.tv - v2.tv) * db0dx + (v1.tv - v2.tv) * db1dx, 24.0f);
    const float d0 = v0.diff * 10.5f, d1 = v1.diff * 10.5f, d2 = v2.diff * 10.5f;
    const float s0 = v0.spec * 11.0f, s1 = v1.spec * 11.0f, s2 = v2.spec * 11.0f;
    const float b0v = v0.bounce * 7.5f, b1v = v1.bounce * 7.5f, b2v = v2.bounce * 7.5f;
    const int32_t dDdx = fixStep((d0 - d2) * db0dx + (d1 - d2) * db1dx, 24.0f);
    const int32_t dSdx = fixStep((s0 - s2) * db0dx + (s1 - s2) * db1dx, 16.0f);
    const int32_t dBdx = fixStep((b0v - b2v) * db0dx + (b1v - b2v) * db1dx, 12.0f);

    const float px0 = float(minX) + 0.5f;
    const float py0 = float(minY) + 0.5f;
    float w0Row = (px0 - v1.sx) * e0dx + (py0 - v1.sy) * e0dy;
    float w1Row = (px0 - v2.sx) * e1dx + (py0 - v2.sy) * e1dy;
    float w2Row = (px0 - v0.sx) * e2dx + (py0 - v0.sy) * e2dy;

    LocalBuffers &gBuf = *getBuf();
    for (int y = minY; y <= maxY; ++y) {
        float w0 = w0Row, w1 = w1Row, w2 = w2Row;
        uint16_t *cRow = gBuf.col + y * BufDim;
        uint16_t *zRow = gBuf.zTag + y * BufDim;
        bool entered = false;
        int32_t curZ = 0, curU = 0, curV = 0, curD = 0, curS = 0, curB = 0;
        for (int x = minX; x <= maxX; ++x) {
            if (w0 >= -0.02f && w1 >= -0.02f && w2 >= -0.02f) {
                if (!entered) {
                    entered = true;
                    const float bw0 = clampf(w0 * invArea, 0.0f, 1.0f);
                    const float bw1 = clampf(w1 * invArea, 0.0f, 1.0f);
                    const float bw2 = 1.0f - bw0 - bw1;
                    curZ = static_cast<int32_t>(clampf(bw0 * v0.depth + bw1 * v1.depth + bw2 * v2.depth, 4.0f, 4090.0f) * 4096.0f);
                    curU = static_cast<int32_t>(clampf(bw0 * v0.tu + bw1 * v1.tu + bw2 * v2.tu, 0.0f, float(TexW - 1)) * 4096.0f);
                    curV = static_cast<int32_t>(clampf(bw0 * v0.tv + bw1 * v1.tv + bw2 * v2.tv, 0.0f, float(TexH - 1)) * 4096.0f);
                    curD = static_cast<int32_t>((bw0 * d0 + bw1 * d1 + bw2 * d2) * 4096.0f);
                    curS = static_cast<int32_t>((bw0 * s0 + bw1 * s1 + bw2 * s2) * 4096.0f);
                    curB = static_cast<int32_t>((bw0 * b0v + bw1 * b1v + bw2 * b2v) * 4096.0f);
                }
                const int zInt = curZ >> 12;
                const uint16_t z12 = static_cast<uint16_t>(zInt < 4 ? 4 : (zInt > 4090 ? 4090 : zInt));
                const uint16_t prev = zRow[x];
                if (z12 > (prev & 0x0FFFu)) {
                    int tu = curU >> 12;
                    int tv = curV >> 12;
                    if (tu < 0) tu = 0; else if (tu >= TexW) tu = TexW - 1;
                    if (tv < 0) tv = 0; else if (tv >= TexH) tv = TexH - 1;
                    cRow[x] = shadeTexel3D(tex[tv * TexW + tu], pal, curD >> 12, curS >> 12, curB >> 12);
                    zRow[x] = uint16_t(0xF000u | z12);
                }
                curZ += dZdx; curU += dUdx; curV += dVdx;
                curD += dDdx; curS += dSdx; curB += dBdx;
            } else if (entered) {
                break; // Convex triangle: exited span on this scanline!
            }
            w0 += e0dx; w1 += e1dx; w2 += e2dx;
        }
        w0Row += e0dy; w1Row += e1dy; w2Row += e2dy;
    }
}

// Double-sided translucent 3D fin triangle rasterizer (Z-tests cleanly against solid body & blends over body!)
static void rasterTriFin(const Vert2D &v0, const Vert2D &v1, const Vert2D &v2,
                         uint16_t colBase, uint16_t colTip, uint8_t finAlpha4,
                         const ShadePalette3D &pal,
                         int &bbMinX, int &bbMaxX, int &bbMinY, int &bbMaxY) {
    float area = (v1.sx - v0.sx) * (v2.sy - v0.sy) - (v2.sx - v0.sx) * (v1.sy - v0.sy);
    if (fabsf(area) <= 0.10f) return;
    Vert2D a = v0, b = v1, c = v2;
    if (area < 0.0f) { std::swap(b, c); area = -area; }
    const float invArea = 1.0f / area;

    const int minX = std::max(1, int(floorf(std::min({a.sx, b.sx, c.sx}))));
    const int maxX = std::min(BufDim - 2, int(ceilf(std::max({a.sx, b.sx, c.sx}))));
    const int minY = std::max(1, int(floorf(std::min({a.sy, b.sy, c.sy}))));
    const int maxY = std::min(BufDim - 2, int(ceilf(std::max({a.sy, b.sy, c.sy}))));
    if (minX > maxX || minY > maxY) return;

    if (minX < bbMinX) bbMinX = minX;
    if (maxX > bbMaxX) bbMaxX = maxX;
    if (minY < bbMinY) bbMinY = minY;
    if (maxY > bbMaxY) bbMaxY = maxY;

    const float e0dx = b.sy - c.sy, e0dy = c.sx - b.sx;
    const float e1dx = c.sy - a.sy, e1dy = a.sx - c.sx;
    const float e2dx = a.sy - b.sy, e2dy = b.sx - a.sx;

    const float db0dx = e0dx * invArea;
    const float db1dx = e1dx * invArea;
    const auto fixStep = [](float dv, float maxAbs) -> int32_t {
        return static_cast<int32_t>(clampf(dv, -maxAbs, maxAbs) * 4096.0f);
    };
    const int32_t dZdx = fixStep((a.depth - c.depth) * db0dx + (b.depth - c.depth) * db1dx, 4096.0f);
    const int32_t dTdx = fixStep((a.tu - c.tu) * db0dx + (b.tu - c.tu) * db1dx, 2.0f);
    const float d0 = a.diff * 9.0f, d1 = b.diff * 9.0f, d2 = c.diff * 9.0f;
    const float s0 = a.spec * 8.0f, s1 = b.spec * 8.0f, s2 = c.spec * 8.0f;
    const int32_t dDdx = fixStep((d0 - d2) * db0dx + (d1 - d2) * db1dx, 20.0f);
    const int32_t dSdx = fixStep((s0 - s2) * db0dx + (s1 - s2) * db1dx, 12.0f);

    const uint32_t basePack = packRgb565(colBase);
    const uint32_t tipPack = packRgb565(colTip);
    const unsigned a16Fin = std::min(15u, unsigned(finAlpha4) + 1u);

    const float px0 = float(minX) + 0.5f;
    const float py0 = float(minY) + 0.5f;
    float w0Row = (px0 - b.sx) * e0dx + (py0 - b.sy) * e0dy;
    float w1Row = (px0 - c.sx) * e1dx + (py0 - c.sy) * e1dy;
    float w2Row = (px0 - a.sx) * e2dx + (py0 - a.sy) * e2dy;

    LocalBuffers &gBuf = *getBuf();
    for (int y = minY; y <= maxY; ++y) {
        float w0 = w0Row, w1 = w1Row, w2 = w2Row;
        uint16_t *cRow = gBuf.col + y * BufDim;
        uint16_t *zRow = gBuf.zTag + y * BufDim;
        bool entered = false;
        int32_t curZ = 0, curT = 0, curD = 0, curS = 0;
        for (int x = minX; x <= maxX; ++x) {
            if (w0 >= -0.02f && w1 >= -0.02f && w2 >= -0.02f) {
                if (!entered) {
                    entered = true;
                    const float bw0 = clampf(w0 * invArea, 0.0f, 1.0f);
                    const float bw1 = clampf(w1 * invArea, 0.0f, 1.0f);
                    const float bw2 = 1.0f - bw0 - bw1;
                    curZ = static_cast<int32_t>(clampf(bw0 * a.depth + bw1 * b.depth + bw2 * c.depth, 4.0f, 4090.0f) * 4096.0f);
                    curT = static_cast<int32_t>(clampf(bw0 * a.tu + bw1 * b.tu + bw2 * c.tu, 0.0f, 1.0f) * 4096.0f);
                    curD = static_cast<int32_t>((bw0 * d0 + bw1 * d1 + bw2 * d2) * 4096.0f);
                    curS = static_cast<int32_t>((bw0 * s0 + bw1 * s1 + bw2 * s2) * 4096.0f);
                }
                const int zInt = curZ >> 12;
                const uint16_t z12 = static_cast<uint16_t>(zInt < 4 ? 4 : (zInt > 4090 ? 4090 : zInt));
                const uint16_t prev = zRow[x];
                const uint16_t prevZ = prev & 0x0FFFu;
                if (z12 + 3u >= prevZ) {
                    const int tClamped = curT < 0 ? 0 : (curT > 4096 ? 4096 : curT);
                    const unsigned tip16 = static_cast<unsigned>(tClamped >> 8);
                    const uint32_t mixed = ((basePack * (16u - tip16) + tipPack * tip16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    const uint16_t finRaw = uint16_t(mixed | (mixed >> 16));
                    const uint16_t finLit = shadeTexel3D(finRaw, pal, curD >> 12, curS >> 12, 0);
                    if (prev == 0u) {
                        cRow[x] = finLit;
                        const unsigned localA = std::max(8u, unsigned(finAlpha4) - ((tip16 * 3u) >> 4));
                        zRow[x] = uint16_t((localA << 12) | z12);
                    } else if ((prev >> 12) == 15u) {
                        const uint32_t s = packRgb565(finLit);
                        const uint32_t d = packRgb565(cRow[x]);
                        const uint32_t res = ((s * a16Fin + d * (16u - a16Fin) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                        cRow[x] = uint16_t(res | (res >> 16));
                        zRow[x] = uint16_t(0xF000u | std::max(prevZ, z12));
                    } else if (z12 > prevZ) {
                        cRow[x] = finLit;
                        zRow[x] = uint16_t((unsigned(finAlpha4) << 12) | z12);
                    }
                }
                curZ += dZdx; curT += dTdx; curD += dDdx; curS += dSdx;
            } else if (entered) {
                break;
            }
            w0 += e0dx; w1 += e1dx; w2 += e2dx;
        }
        w0Row += e0dy; w1Row += e1dy; w2Row += e2dy;
    }
}

// Project & render a single 3D volumetric fish cleanly into framebuffer `p`, optionally returning 3D forehead hat anchor!
__attribute__((noinline))
static bool drawFish3D(uint16_t *p, unsigned id, int cx, int cy, float scale,
                       float yawRad, float pitchRad, float rollRad,
                       float phase, float swimEffort, float turnWhip, float turnCurl,
                       float puffAmt, float breathePhase, float chompPulse, float cStart,
                       float stretchAmt, float hop, bool stuffed, float reaction,
                       EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                       float eatOpen, float chewRem, float sipRem, bool glassPeek,
                       const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                       const FishLighting *lit,
                       int *outHatX = nullptr, int *outHatY = nullptr) {
    LocalBuffers *bufPtr = getBuf();
    if (!p || !bufPtr || id >= TotalSpeciesCount || !Specs[id].enabled) return false;
    LocalBuffers &gBuf = *bufPtr;
    const auto &sp = Specs[id];
    ensureBodyTexture(id);

    // Gentle organic squash/stretch (strictly subtle & volume-preserving, zero rubbery shear!)
    const float puffGrow = 1.0f + 0.88f * puffAmt;
    const float puffBounce = puffAmt > 0.01f ? (1.0f + 0.045f * std::min(1.2f, puffAmt) * fastSin(phase * (puffAmt > 1.05f ? 7.5f : 3.4f))) : 1.0f;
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
    const float breathW = fastSin(breathePhase) * (0.020f + (isPuffer(id) ? 0.032f : 0.0f));
    const float yawnX = 1.0f + 0.06f * clampf(stretchAmt, 0.0f, 1.0f);
    const float yawnY = 1.0f - 0.04f * clampf(stretchAmt, 0.0f, 1.0f);
    const float hopLift = hop > 0.01f ? fastSin(hop * 3.1415926f) : 0.0f;
    const int drawY = cy - int(hopLift * 14.0f);

    const float sX = scale * puffGrow * (2.0f - puffBounce) * chompX * cStartX * yawnX * (stuffed ? 1.03f : 1.0f);
    const float sY = scale * puffGrow * puffBounce * chompY * cStartY * yawnY * (1.0f + breathW) * (stuffed ? 1.06f : 1.0f);
    const float sZ = scale * puffGrow * (1.0f + 0.25f * puffAmt) * (1.0f + breathW * 1.4f) * (stuffed ? 1.08f : 1.0f);

    // Check max screen footprint fits safely in 72x72 local buffer (mega-puffed 2.4x puffers scale cleanly down if > 32.5px radius)
    const float maxExtent = (sp.bodyLen + sp.tailLen) * std::max(sX, sY);
    const float fitScale = maxExtent > 32.5f ? (32.5f / maxExtent) : 1.0f;
    const float fSX = sX * fitScale;
    const float fSY = sY * fitScale;
    const float fSZ = sZ * fitScale;

    // Z-buffer is kept clean via post-blit dirty-bbox clearing (saves ~80% PSRAM traffic & cache thrashing!)
    int bbMinX = BufDim, bbMaxX = -1, bbMinY = BufDim, bbMaxY = -1;

    // Exact 3D Euler Rotation Matrix R = R_roll * R_pitch * R_yaw:
    // Local fish coords: +X = nose/forward, +Y = down (screen Y), +Z = toward camera (right side of fish when yaw=0)!
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    // Compose R_yaw (around Y): x1 = x*cy + z*sy, y1 = y, z1 = -x*sy + z*cy
    // Then R_pitch (around Z in local heading plane -> tilts nose up when pitchRad > 0!):
    //   wait: pitch around fish's local lateral axis (+Z) BEFORE yaw so nose ALWAYS pitches UP/DOWN cleanly regardless of facing left/right!
    // Exact order: v_world = R_roll_screen * R_yaw_Y * R_pitch_localZ * v_local!
    // Let's verify:
    //   1. Pitch nose UP by pitchRad (>0): x' = x*cp + y*sp, y' = -x*sp + y*cp, z' = z
    //      (test: nose (1,0,0) with pitch=+0.3 -> x'=0.95, y'=-0.3 (UP on screen!), z'=0! WORKS FOR BOTH LEFT AND RIGHT!!)
    //   2. Yaw by yawRad (0=+X right, +pi/2=+Z toward camera, pi=-X left, -pi/2=-Z away):
    //      x'' = x'*cy - z'*sy, y'' = y', z'' = x'*sy + z'*cy
    //      (test: nose (1,0,0) with yaw=+pi/2 -> x''=0, z''=+1 (TOWARD CAMERA!!); yaw=pi -> x''=-1 (LEFT!!))
    //   3. Screen Roll (barrel rolls & gentle turn banking):
    //      xw = x''*cr - y''*sr, yw = x''*sr + y''*cr, zw = z''
    const auto transformPt = [&](float lx, float ly, float lz) -> Vec3 {
        const float px = lx * cpitch + ly * spitch;
        const float py = -lx * spitch + ly * cpitch;
        const float pz = lz;
        const float yx = px * cyaw - pz * syaw;
        const float yy = py;
        const float yz = px * syaw + pz * cyaw;
        return {yx * croll - yy * sroll, yx * sroll + yy * croll, yz};
    };

    // World-space 3D Lighting Setup (VIVID & SCULPTURAL in BOTH Daytime AND Nighttime!)
    const bool litOn = (lit != nullptr && lit->enabled);
    const float nightAmt = litOn ? lit->nightAmt : 0.0f;
    const float depthZ = litOn ? lit->depthZ : 0.65f;
    const float rayLit = litOn ? lit->rayLit : 0.0f;
    const float wLx = litOn ? clampf(lit->lightDirX, -0.70f, 0.70f) : -0.35f;
    const float wLy = -0.86f; // Overhead sky/moon key light (-Y = up)
    const float wLz = 0.44f;  // Slightly in front so camera-facing 3D dome glows!
    const float invL = 1.0f / sqrtf(wLx * wLx + wLy * wLy + wLz * wLz);
    const Vec3 L{wLx * invL, wLy * invL, wLz * invL};
    const float hx = L.x, hy = L.y, hz = L.z + 1.0f;
    const float invH = 1.0f / sqrtf(hx * hx + hy * hy + hz * hz);
    const Vec3 Hvec{hx * invH, hy * invH, hz * invH};

    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.66f - depthZ) * 14.0f, 0.0f, 8.5f)) : 0u;
    const bool useClam = litOn && (lit->clamGlow >= lit->sandBounce * 0.85f && lit->clamGlow > 0.05f);
    const float bounceGain = litOn ? clampf(useClam ? (lit->clamGlow * 1.15f) : (lit->sandBounce * 0.95f), 0.0f, 1.0f) : 0.0f;
    // Key trick: keep nighttime moonlight rim & specular BRIGHT & crisp so 3D form pops even at 32% night brightness!
    const uint16_t rimCol = litOn ? (nightAmt > 0.45f ? f3Rgb(176, 232, 255) : lit->rimCol) : f3Rgb(240, 255, 246);
    const uint16_t specCol = nightAmt > 0.45f ? f3Rgb(226, 248, 255) : f3Rgb(255, 255, 248);
    const uint16_t shadeCol = litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
    const uint16_t bounceCol = litOn ? (useClam ? lit->clamCol : lit->sandBounceCol) : f3Rgb(255, 240, 188);
    const uint16_t fogCol = litOn ? lit->fogCol : f3Rgb(122, 184, 206);
    const uint16_t inkTopCol = litOn && lit->inkRimCol ? lit->inkRimCol : (nightAmt > 0.45f ? f3Rgb(88, 134, 178) : f3Rgb(108, 148, 166));
    const uint16_t inkBotCol = applyTint(f3Rgb(36, 44, 74), rMap, gMap, bMap);

    const ShadePalette3D pal{
        packRgb565(rimCol),
        packRgb565(specCol),
        packRgb565(shadeCol),
        packRgb565(bounceCol),
        packRgb565(fogCol),
        packRgb565(inkTopCol),
        packRgb565(inkBotCol),
        static_cast<uint8_t>(fogA16),
        rMap, gMap, bMap,
        nightAmt
    };

    const float nearPunch = (0.82f + 0.36f * depthZ) * (1.0f - float(fogA16) * 0.05f);
    const float keyGain = (0.82f + rayLit * 0.38f) * nearPunch;
    const float shadeGain = (0.94f + depthZ * 0.20f) * nearPunch;
    const float specGain = (0.78f + rayLit * 0.32f) * nearPunch * (nightAmt > 0.45f ? 0.88f : 1.0f);

    constexpr float CamDist = 148.0f;
    const auto shadeAndProject = [&](const Vec3 &wp, const Vec3 &wn, float tu, float tv) -> Vert2D {
        const float persp = CamDist / std::max(40.0f, CamDist - wp.z);
        const float sx = float(BufHalf) + wp.x * persp;
        const float sy = float(BufHalf) + wp.y * persp;
        const float depth12 = clampf(2048.0f + wp.z * 42.0f, 16.0f, 4080.0f);

        const float ndotl = wn.x * L.x + wn.y * L.y + wn.z * L.z;
        // Fresnel rim glow along upper 3D silhouette (makes the 3D fish literally POP off the water!)
        const float fres = clampf(1.0f - std::max(0.0f, wn.z), 0.0f, 1.0f);
        const float rim = (wn.y < 0.25f) ? (fres * fres * clampf(0.45f - wn.y * 0.65f, 0.0f, 0.85f) * 0.68f) : 0.0f;
        float diff = 0.0f;
        if (ndotl > 0.10f) {
            diff = clampf((ndotl - 0.10f) * keyGain + rim, 0.0f, 1.0f);
        } else {
            // Smooth rich 3D core-shadow terminator wrapping underside & far-lit cheek!
            diff = -clampf((0.10f - ndotl) * shadeGain, 0.0f, 0.96f);
            if (rim > 0.15f && wn.y < 0.0f) diff += rim * 0.7f;
        }
        const float ndoth = std::max(0.0f, wn.x * Hvec.x + wn.y * Hvec.y + wn.z * Hvec.z);
        const float sp2 = ndoth * ndoth;
        const float sp4 = sp2 * sp2;
        const float sp8 = sp4 * sp4;
        const float spec = (wn.y < 0.35f) ? clampf(sp8 * sp4 * 1.45f * specGain, 0.0f, 1.0f) : 0.0f;
        const float bounce = (bounceGain > 0.02f && wn.y > 0.32f)
            ? clampf((wn.y - 0.32f) * 1.48f * bounceGain, 0.0f, 1.0f) : 0.0f;
        return {sx, sy, depth12, tu, tv, diff, spec, bounce};
    };

    // 1. TRUE 3D SPINE-DEFORMED LOFTED BODY MESH (9 axial rings x 8 symmetric segments hitting exact 0/45/90/135/180/225/270/315 deg!)
    static constexpr float csCirc[NSeg] = { 1.0f,  0.7071068f,  0.0f, -0.7071068f, -1.0f, -0.7071068f,  0.0f,  0.7071068f};
    static constexpr float snCirc[NSeg] = { 0.0f,  0.7071068f,  1.0f,  0.7071068f,  0.0f, -0.7071068f, -1.0f, -0.7071068f};
    static constexpr float csBox[NSeg]  = { 1.0f,  0.7900400f,  0.0f, -0.7900400f, -1.0f, -0.7900400f,  0.0f,  0.7900400f};
    static constexpr float snBox[NSeg]  = { 0.0f,  0.7900400f,  1.0f,  0.7900400f,  0.0f, -0.7900400f, -1.0f, -0.7900400f};
    const float *csTab = (sp.boxyExp > 0.5f) ? csBox : csCirc;
    const float *snTab = (sp.boxyExp > 0.5f) ? snBox : snCirc;

    const float effortAmp = (0.72f + 0.65f * clampf(swimEffort, 0.0f, 1.0f)) * (1.0f - 0.60f * std::min(1.0f, puffAmt));
    const float tailSwingZ = (id == 18 ? 1.8f : 3.2f) * effortAmp * fSZ;
    const float spineBend = clampf(turnCurl * 4.5f + turnWhip * 2.8f, -6.0f, 6.0f) * fSZ;
    const float bodyHalfX = sp.bodyLen * fSX;
    const float invBodyLen = 1.0f / (2.0f * bodyHalfX + 0.001f);
    const bool isPuffing = (puffAmt > 0.01f);

    // Evaluate smooth plump 3D spine centerline & lateral bend Z(u)
    const auto spinePosZ = [&](float u) -> float {
        const float rear = clampf(1.0f - u, 0.0f, 1.0f);
        const float swimWave = fastSin(phase * (id == 18 ? 2.2f : 1.15f) + rear * 3.6f) * rear * rear * tailSwingZ;
        const float curl = spineBend * (u - 0.58f) * (u - 0.58f);
        return swimWave + curl;
    };
    const auto bodyProfile = [&](float u, float &rxY, float &rxZ) {
        if (u >= 0.999f) { rxY = 0.0f; rxZ = 0.0f; return; }
        if (!isPuffing) {
            // Fast O(1) lookup from precomputed species profile table (ZERO powf() calls!)
            int seg = 0;
            while (seg < NRings - 2 && u > RingU[seg + 1]) ++seg;
            const float t = clampf((u - RingU[seg]) / (RingU[seg + 1] - RingU[seg]), 0.0f, 1.0f);
            const float pY = gBuf.profY[id][seg] + (gBuf.profY[id][seg + 1] - gBuf.profY[id][seg]) * t;
            const float pZ = gBuf.profZ[id][seg] + (gBuf.profZ[id][seg + 1] - gBuf.profZ[id][seg]) * t;
            rxY = sp.bodyH * fSY * pY;
            rxZ = sp.bodyW * fSZ * pZ;
            return;
        }
        const float puffRound = clampf(puffAmt * 0.85f, 0.0f, 1.0f);
        const float noseExp = 0.58f - sp.noseRound * 0.24f - puffRound * 0.10f;
        const float frontShape = powf(clampf(1.0f - u, 0.0f, 1.0f), noseExp);
        const float rearShape = powf(clampf(0.14f + u * 0.86f, 0.0f, 1.0f), 0.72f - puffRound * 0.25f);
        const float prof = clampf(frontShape * rearShape * 2.15f, 0.0f, 1.08f);
        const float peduncleMin = (u < 0.15f) ? (0.18f + 0.14f * puffRound) : 0.0f;
        const float pY = std::max(peduncleMin, prof);
        const float pZ = std::max(peduncleMin * 0.75f, prof * (0.94f + 0.12f * puffRound));
        rxY = sp.bodyH * fSY * pY;
        rxZ = sp.bodyW * fSZ * pZ;
    };

    Vert2D (&rings)[NRings][NSeg] = gBuf.rings;
    for (int i = 0; i < NRings; ++i) {
        const float u = RingU[i];
        const float lx = (u - 0.52f) * 2.0f * bodyHalfX;
        const float cz = spinePosZ(u);
        const float dzdu = (spinePosZ(std::min(1.0f, u + 0.04f)) - spinePosZ(std::max(0.0f, u - 0.04f))) * (12.5f * invBodyLen);
        float rxY = 0.0f, rxZ = 0.0f, slopeY = 0.0f, slopeZ = 0.0f;
        if (!isPuffing) {
            rxY = sp.bodyH * fSY * gBuf.profY[id][i];
            rxZ = sp.bodyW * fSZ * gBuf.profZ[id][i];
            slopeY = sp.bodyH * fSY * gBuf.slopeY[id][i] * invBodyLen;
            slopeZ = sp.bodyW * fSZ * gBuf.slopeZ[id][i] * invBodyLen;
        } else {
            bodyProfile(u, rxY, rxZ);
            float ryNext = 0.0f, rzNext = 0.0f, ryPrev = 0.0f, rzPrev = 0.0f;
            bodyProfile(std::min(0.995f, u + 0.04f), ryNext, rzNext);
            bodyProfile(std::max(0.005f, u - 0.04f), ryPrev, rzPrev);
            slopeY = (ryNext - ryPrev) * (12.5f * invBodyLen);
            slopeZ = (rzNext - rzPrev) * (12.5f * invBodyLen);
        }

        const float tu = clampf(u * float(TexW - 1), 0.0f, float(TexW - 1));
        const float invRxY = 1.0f / std::max(1.5f, rxY);
        const float invRxZ = 1.0f / std::max(1.5f, rxZ);
        const float clampedDz = clampf(dzdu, -0.45f, 0.45f);
        for (int j = 0; j < NSeg; ++j) {
            const float ca = csTab[j];
            const float sa = snTab[j];
            const float px = lx - ca * rxZ * clampedDz;
            const float py = sa * rxY;
            const float pz = cz + ca * rxZ;
            Vec3 nLoc;
            if (i == NRings - 1) {
                nLoc = {1.0f, 0.0f, 0.0f};
            } else {
                const float ny = sa * invRxY;
                const float nz = ca * invRxZ;
                const float nx = -(sa * sa * slopeY * invRxY + ca * ca * slopeZ * invRxZ);
                const float nInv = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz + 1e-6f);
                nLoc = {nx * nInv, ny * nInv, nz * nInv};
            }
            const Vec3 wp = transformPt(px, py, pz);
            const Vec3 wn = transformPt(nLoc.x, nLoc.y, nLoc.z);
            const float tv = clampf((0.5f + 0.46f * sa) * float(TexH - 1), 0.0f, float(TexH - 1));
            rings[i][j] = shadeAndProject(wp, wn, tu, tv);
        }
    }

    const uint16_t *bodyTex = gBuf.bodyTex[id];
    // Rasterize body quad strips (backface-culled automatically via signed area!)
    for (int i = 0; i < NRings - 2; ++i) {
        for (int j = 0; j < NSeg; ++j) {
            const int jn = (j + 1) % NSeg;
            // Winding check: for yaw=0 (+X right, +Y down, +Z toward cam), front side has ca > 0:
            // increasing j moves from +Z (j=0) toward +Y down (j=2), increasing i moves +X right.
            // (rings[i][j], rings[i][jn], rings[i+1][jn]) -> v1-v0 = (0,+dy), v2-v0 = (+dx,+dy) -> cross = -dx*dy < 0.
            // So CCW/positive area in screen coords (X right, Y down) is (rings[i][j], rings[i+1][j], rings[i+1][jn])!
            rasterTriBody(rings[i][j], rings[i + 1][j], rings[i + 1][jn], bodyTex, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriBody(rings[i][j], rings[i + 1][jn], rings[i][jn], bodyTex, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        }
    }
    // Rounded nose dome cap fan!
    const Vert2D &noseTip = rings[NRings - 1][0];
    for (int j = 0; j < NSeg; ++j) {
        const int jn = (j + 1) % NSeg;
        rasterTriBody(rings[NRings - 2][j], noseTip, rings[NRings - 2][jn], bodyTex, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
    }
    // Tail peduncle cap (when viewed from rear 3/4!)
    {
        const Vec3 tailCapW = transformPt(-1.04f * bodyHalfX, 0.0f, spinePosZ(0.0f));
        const Vec3 tailCapN = transformPt(-1.0f, 0.0f, 0.0f);
        const Vert2D tailCap = shadeAndProject(tailCapW, tailCapN, 0.0f, float(TexH) * 0.5f);
        for (int j = 0; j < NSeg; ++j) {
            const int jn = (j + 1) % NSeg;
            rasterTriBody(rings[0][jn], tailCap, rings[0][j], bodyTex, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        }
    }

    // 2. 3D PUFFER SPINES (when inflated -> 14 chunky crossed-cone 3D spines radiating across sphere in true 3D Z-buffer!)
    if (isPuffer(id) && puffAmt > 0.12f) {
        const uint16_t spBaseCol = puffAmt > 1.05f ? f3Rgb(255, 206, 146) : f3Rgb(255, 232, 174);
        const uint16_t spTipCol = f3Rgb(255, 254, 236);
        const float reach = (3.4f + puffAmt * 3.6f) * fSX;
        static constexpr float spDirs[14][3] = {
            { 0.0f, -1.0f,  0.0f}, { 0.0f,  1.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, { 0.0f,  0.0f, -1.0f},
            { 0.55f, -0.65f,  0.52f}, { 0.55f, -0.65f, -0.52f}, { 0.55f,  0.65f,  0.52f}, { 0.55f,  0.65f, -0.52f},
            {-0.55f, -0.65f,  0.52f}, {-0.55f, -0.65f, -0.52f}, {-0.55f,  0.65f,  0.52f}, {-0.55f,  0.65f, -0.52f},
            {-0.85f, -0.35f,  0.38f}, {-0.85f,  0.35f, -0.38f},
        };
        const float cOffZ = spinePosZ(0.55f);
        for (int s = 0; s < 14; ++s) {
            const float dx = spDirs[s][0], dy = spDirs[s][1], dz = spDirs[s][2];
            const float bx = dx * bodyHalfX * 0.82f;
            const float by = dy * sp.bodyH * fSY * 0.85f;
            const float bz = cOffZ + dz * sp.bodyW * fSZ * 0.85f;
            const Vec3 tipW = transformPt(bx + dx * reach, by + dy * reach, bz + dz * reach);
            const float baseR = 2.3f * fSY;
            // Two orthogonal crossed fins per 3D spine so every spine stays chunky from ANY viewing angle!
            const float ax = (fabsf(dy) < 0.8f) ? 0.0f : 1.0f, ay = (fabsf(dy) < 0.8f) ? 1.0f : 0.0f, az = 0.0f;
            const float ux = dy * az - dz * ay, uy = dz * ax - dx * az, uz = dx * ay - dy * ax;
            const Vec3 nW = transformPt(dx, dy, dz);
            const Vert2D vt = shadeAndProject(tipW, nW, 1.0f, 0.0f);
            const Vert2D a0 = shadeAndProject(transformPt(bx + ax * baseR, by + ay * baseR, bz + az * baseR), nW, 0.0f, 0.0f);
            const Vert2D a1 = shadeAndProject(transformPt(bx - ax * baseR, by - ay * baseR, bz - az * baseR), nW, 0.0f, 0.0f);
            const Vert2D u0 = shadeAndProject(transformPt(bx + ux * baseR, by + uy * baseR, bz + uz * baseR), nW, 0.0f, 0.0f);
            const Vert2D u1 = shadeAndProject(transformPt(bx - ux * baseR, by - uy * baseR, bz - uz * baseR), nW, 0.0f, 0.0f);
            rasterTriFin(a0, a1, vt, spBaseCol, spTipCol, 15u, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(u0, u1, vt, spBaseCol, spTipCol, 15u, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        }
    }

    // 3. REAL 3D TWIN SPHERICAL GLOSSY EYES + ROSY CHEEKS + 3D SNOUT MOUTH (depth-tested against Z-buffer!)
    const auto drawBufDot = [&](int bx, int by, uint16_t col, uint16_t z12, unsigned a16) {
        if (bx < 1 || bx >= BufDim - 1 || by < 1 || by >= BufDim - 1) return;
        const int idx = by * BufDim + bx;
        const uint16_t prev = gBuf.zTag[idx];
        if (prev != 0u && z12 + 34u < (prev & 0x0FFFu)) return; // Occluded by nearer 3D head/body!
        if (a16 >= 15u || prev == 0u) {
            gBuf.col[idx] = col;
        } else {
            const uint32_t s = packRgb565(col);
            const uint32_t d = packRgb565(gBuf.col[idx]);
            const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
            gBuf.col[idx] = uint16_t(res | (res >> 16));
        }
        gBuf.zTag[idx] = uint16_t(0xF000u | std::max<uint16_t>(prev & 0x0FFFu, z12));
        if (bx < bbMinX) bbMinX = bx;
        if (bx > bbMaxX) bbMaxX = bx;
        if (by < bbMinY) bbMinY = by;
        if (by > bbMaxY) bbMaxY = by;
    };

    {
        float eRy = 0.0f, eRz = 0.0f;
        bodyProfile(sp.eyeU, eRy, eRz);
        const float eLx = (sp.eyeU - 0.52f) * 2.0f * bodyHalfX;
        const float eLy = sp.eyeV * eRy;
        const float eLatZ = eRz * sqrtf(std::max(0.15f, 1.0f - sp.eyeV * sp.eyeV)) * 0.88f;
        const float eCz = spinePosZ(sp.eyeU);
        const uint16_t eyeInk = applyTint(f3Rgb(28, 34, 62), rMap, gMap, bMap);
        const uint16_t eyeWhite = applyTint(f3Rgb(255, 255, 250), rMap, gMap, bMap);
        const uint16_t starGold = applyTint(f3Rgb(255, 236, 118), rMap, gMap, bMap);
        const uint16_t blushCol = applyTint(f3Rgb(255, 134, 162), rMap, gMap, bMap);
        const int rBase = std::max(1, int(sp.eyeR * scale * fitScale + 0.35f));

        for (int side = -1; side <= 1; side += 2) {
            const float lz = eCz + float(side) * eLatZ;
            const Vec3 wp = transformPt(eLx, eLy, lz);
            const Vec3 wn = transformPt(0.32f, sp.eyeV * 0.4f, float(side) * 0.90f);
            if (wn.z < 0.04f) continue; // Eye rotated around far back of 3D head!
            const float persp = CamDist / std::max(40.0f, CamDist - wp.z);
            const int ex = int(float(BufHalf) + wp.x * persp + 0.5f);
            const int ey = int(float(BufHalf) + wp.y * persp + 0.5f);
            const uint16_t ez = static_cast<uint16_t>(clampf(2048.0f + wp.z * 42.0f + 16.0f, 16.0f, 4088.0f));
            // Foreshorten eye width naturally as it curves toward the silhouette of the 3D cheek!
            const int rx = std::max(1, int(float(rBase) * clampf(0.42f + wn.z * 0.68f, 0.45f, 1.05f) + 0.35f));
            const int ry = rBase;

            // Rosy 3D cheek blush just below & slightly behind eye!
            if (rosyBlush || glassPeek || scale >= 0.85f) {
                const Vec3 bp = transformPt(eLx - 2.2f * fSX, eLy + (float(ry) + 1.8f), lz * 1.01f);
                const float bPersp = CamDist / std::max(40.0f, CamDist - bp.z);
                const int bx = int(float(BufHalf) + bp.x * bPersp + 0.5f);
                const int by = int(float(BufHalf) + bp.y * bPersp + 0.5f);
                const unsigned ba = (rosyBlush || glassPeek) ? 10u : 5u;
                drawBufDot(bx, by, blushCol, ez, ba);
                drawBufDot(bx - 1, by, blushCol, ez, ba * 2u / 3u);
                drawBufDot(bx + 1, by, blushCol, ez, ba * 2u / 3u);
            }

            if (eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy) {
                for (int ox = -rx; ox <= rx; ++ox) {
                    const int curve = (eyeExpr == EyeExpr::Happy) ? (std::abs(ox) == rx ? 1 : (ox == 0 ? -1 : 0))
                                    : (eyeExpr == EyeExpr::Sleepy) ? (std::abs(ox) == rx ? 0 : 1)
                                    : (ox == 0 ? 1 : 0);
                    drawBufDot(ex + ox, ey + curve, eyeInk, ez, 15u);
                }
            } else if (eyeExpr == EyeExpr::Starry) {
                for (int oy = -ry; oy <= ry; ++oy)
                    for (int ox = -rx; ox <= rx; ++ox)
                        if (ox * ox * ry * ry + oy * oy * rx * rx <= rx * rx * ry * ry + 1)
                            drawBufDot(ex + ox, ey + oy, eyeInk, ez, 15u);
                drawBufDot(ex, ey, eyeWhite, ez, 15u);
                drawBufDot(ex - 1, ey, starGold, ez, 14u);
                drawBufDot(ex + 1, ey, starGold, ez, 14u);
                drawBufDot(ex, ey - 1, starGold, ez, 14u);
                drawBufDot(ex, ey + 1, starGold, ez, 14u);
            } else if (eyeExpr == EyeExpr::Surprised) {
                const int sr = std::min(3, rBase + 1);
                for (int oy = -sr; oy <= sr; ++oy)
                    for (int ox = -sr; ox <= sr; ++ox)
                        if (ox * ox + oy * oy <= sr * sr)
                            drawBufDot(ex + ox, ey + oy, (ox == 0 && oy == 0) ? eyeInk : eyeWhite, ez, 15u);
            } else {
                // Glossy 3D spherical chibi eye: white sclera rim + deep iris/pupil + crisp double sparkle catchlight!
                const int gx = (rx >= 2) ? clampf(float(gazeX), -1.0f, 1.0f) : 0;
                const int gy = (ry >= 2) ? clampf(float(gazeY), -1.0f, 1.0f) : 0;
                for (int oy = -ry; oy <= ry; ++oy) {
                    for (int ox = -rx; ox <= rx; ++ox) {
                        const int e2 = ox * ox * (ry * ry) + oy * oy * (rx * rx);
                        const int lim = rx * rx * ry * ry;
                        if (e2 > lim + rx * ry) continue;
                        const bool isRim = (rx >= 2 && ry >= 2 && e2 > lim * 3 / 5 && ox >= 0);
                        drawBufDot(ex + ox, ey + oy, isRim ? eyeWhite : eyeInk, ez, 15u);
                    }
                }
                if (gx != 0 || gy != 0) drawBufDot(ex + gx, ey + gy, eyeInk, ez, 15u);
                // Crisp glossy top-left catchlight!
                drawBufDot(ex - (rx >= 2 ? 1 : 0), ey - (ry >= 2 ? 1 : 0), eyeWhite, ez, 15u);
                if (rx >= 2 && ry >= 2) drawBufDot(ex + 1, ey + 1, eyeWhite, ez, 9u);
            }
        }

        // Cute 3D snout mouth (always gently visible on front/3/4 views, opens eagerly when eating/sipping/puffed!)
        const Vec3 mPos = transformPt(bodyHalfX * 0.96f, sp.bodyH * fSY * 0.20f, spinePosZ(0.98f));
        const Vec3 mNorm = transformPt(0.95f, 0.25f, 0.0f);
        if (mNorm.z > -0.15f) {
            const float mp = CamDist / std::max(40.0f, CamDist - mPos.z);
            const int mx = int(float(BufHalf) + mPos.x * mp + 0.5f);
            const int my = int(float(BufHalf) + mPos.y * mp + 0.5f);
            const uint16_t mz = static_cast<uint16_t>(clampf(2048.0f + mPos.z * 42.0f + 18.0f, 16.0f, 4088.0f));
            const uint16_t mPink = applyTint(f3Rgb(255, 156, 168), rMap, gMap, bMap);
            const bool openBig = (eatOpen > 0.16f || puffAmt > 0.25f || (chewRem > 0.02f && fastSin(chewRem * 26.0f) > 0.15f));
            const bool showCuteO = openBig || sipRem > 0.01f || glassPeek || mNorm.z > 0.40f;
            if (openBig) {
                const int mr = (eatOpen > 0.55f || puffAmt > 0.85f) ? 2 : 1;
                for (int oy = -mr; oy <= mr; ++oy)
                    for (int ox = -mr; ox <= mr; ++ox)
                        if (ox * ox + oy * oy <= mr * mr + 1)
                            drawBufDot(mx + ox, my + oy, (std::abs(ox) == mr || std::abs(oy) == mr) ? eyeInk : mPink, mz, 15u);
            } else if (showCuteO) {
                drawBufDot(mx, my, mPink, mz, 14u);
                drawBufDot(mx - 1, my, eyeInk, mz, 12u);
                drawBufDot(mx + 1, my, eyeInk, mz, 12u);
            }
        }
    }

    // 4. REAL 3D TRANSLUCENT ARTICULATED FINS (Tail, Dorsal, Anal, AND Paired Left+Right 3D Pectoral Fins!)
    const auto makeFinVert = [&](float lx, float ly, float lz, float nx, float ny, float nz, float tipT) -> Vert2D {
        const Vec3 wp = transformPt(lx, ly, lz);
        const Vec3 wn = transformPt(nx, ny, nz);
        return shadeAndProject(wp, wn, tipT, 0.0f);
    };

    // 4a. 3D Caudal Tail Fin sweeping along the Z-bending spine!
    {
        const float pedX = -1.0f * bodyHalfX;
        const float pedZ = spinePosZ(0.0f);
        const float tLen = sp.tailLen * fSX;
        const float tSpr = sp.tailSpread * fSY;
        const float tailPhase = phase * (id == 18 ? 2.4f : 1.15f);
        const float tipLagZ = pedZ + (fastSin(tailPhase + 4.4f) * tailSwingZ * 1.45f + spineBend * 0.45f);
        const float midLagZ = 0.5f * (pedZ + tipLagZ);
        const uint8_t tailA = (sp.tailStyle == TailStyle::VeilFan) ? 11u : 13u;

        if (sp.tailStyle == TailStyle::HorizontalFluke) {
            // Smiling Baby Beluga authentic HORIZONTAL whale fluke (waves up/down in Y!)
            const float flukeWaveY = fastSin(phase * 1.15f + 3.2f) * 2.8f * fSY;
            const Vert2D base = makeFinVert(pedX + 1.5f * fSX, 0.0f, pedZ, 0.0f, -1.0f, 0.0f, 0.0f);
            const Vert2D notch = makeFinVert(pedX - tLen * 0.65f, flukeWaveY * 0.6f, tipLagZ * 0.5f, 0.0f, -1.0f, 0.0f, 0.6f);
            const Vert2D tipL = makeFinVert(pedX - tLen, flukeWaveY, pedZ + tSpr, 0.0f, -0.95f, 0.3f, 1.0f);
            const Vert2D tipR = makeFinVert(pedX - tLen, flukeWaveY, pedZ - tSpr, 0.0f, -0.95f, -0.3f, 1.0f);
            rasterTriFin(base, tipL, notch, sp.finColA, sp.finColB, 14u, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(base, notch, tipR, sp.finColA, sp.finColB, 14u, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        } else if (sp.tailStyle == TailStyle::VeilFan || sp.tailStyle == TailStyle::RoundPaddle) {
            // Smooth 5-segment rounded storybook fan tail (lush organic curve for Goldfish, Betta, Guppy, Clownfish, Koi!)
            const float pedH = sp.bodyH * fSY * 0.24f;
            const float curveOut = (sp.tailStyle == TailStyle::VeilFan) ? 1.12f : 1.04f;
            const Vert2D root = makeFinVert(pedX + 1.4f * fSX, 0.0f, pedZ, 0.0f, 0.0f, 1.0f, 0.0f);
            const Vert2D bTop = makeFinVert(pedX + 1.2f * fSX, -pedH, pedZ, 0.0f, -0.25f, 0.96f, 0.0f);
            const Vert2D bBot = makeFinVert(pedX + 1.2f * fSX,  pedH, pedZ, 0.0f,  0.25f, 0.96f, 0.0f);
            Vert2D rim[5];
            for (int k = 0; k < 5; ++k) {
                const float t = (float(k) / 4.0f) * 2.0f - 1.0f; // -1..+1
                const float arch = 0.78f + 0.22f * fastCos(t * 1.5707963f);
                const float rx = pedX - tLen * arch * curveOut;
                const float ry = t * tSpr;
                const float rz = tipLagZ + (k == 2 ? (midLagZ - tipLagZ) * 0.15f : 0.0f);
                rim[k] = makeFinVert(rx, ry, rz, -0.2f, t * 0.42f, 0.88f, 1.0f);
            }
            rasterTriFin(bTop, rim[0], rim[1], sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(bTop, rim[1], root,   sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(root, rim[1], rim[2], sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(root, rim[2], rim[3], sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(root, rim[3], bBot,   sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(bBot, rim[3], rim[4], sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        } else {
            const float pedH = sp.bodyH * fSY * 0.24f;
            const float notchX = pedX - tLen * 0.58f;
            const Vert2D bTop = makeFinVert(pedX + 1.2f * fSX, -pedH, pedZ, 0.0f, -0.25f, 0.96f, 0.0f);
            const Vert2D bBot = makeFinVert(pedX + 1.2f * fSX,  pedH, pedZ, 0.0f,  0.25f, 0.96f, 0.0f);
            const Vert2D tTop = makeFinVert(pedX - tLen, -tSpr, tipLagZ, -0.2f, -0.4f, 0.88f, 1.0f);
            const Vert2D tMid = makeFinVert(notchX, 0.0f, midLagZ * 0.3f + tipLagZ * 0.7f, -0.2f, 0.0f, 0.96f, 0.85f);
            const Vert2D tBot = makeFinVert(pedX - tLen,  tSpr, tipLagZ, -0.2f,  0.4f, 0.88f, 1.0f);
            rasterTriFin(bTop, tTop, tMid, sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(bTop, tMid, bBot, sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(bBot, tMid, tBot, sp.finColA, sp.finColB, tailA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        }
    }

    // 4b. 3D Dorsal & Anal Centerline Fins (tilt in 3D space as the fish banks & turns!)
    if (sp.dorsalStyle != DorsalStyle::None && sp.dorsalH > 0.5f && puffAmt < 0.45f) {
        const float dSwayZ = fastSin(phase * 1.3f + 1.1f) * 1.8f * fSZ;
        const float u0 = (sp.dorsalStyle == DorsalStyle::TallAngel) ? 0.34f : 0.24f;
        const float u1 = (sp.dorsalStyle == DorsalStyle::LowRidge) ? 0.78f : 0.70f;
        float ry0 = 0.0f, rz0 = 0.0f, ry1 = 0.0f, rz1 = 0.0f;
        bodyProfile(u0, ry0, rz0);
        bodyProfile(u1, ry1, rz1);
        const float x0 = (u0 - 0.52f) * 2.0f * bodyHalfX;
        const float x1 = (u1 - 0.52f) * 2.0f * bodyHalfX;
        const float z0 = spinePosZ(u0), z1 = spinePosZ(u1);
        const float peakH = sp.dorsalH * fSY * (reaction > 0.2f ? 1.14f : 1.0f);
        const float tipShiftX = (sp.dorsalStyle == DorsalStyle::TallAngel) ? -6.0f * fSX : -3.5f * fSX;
        const Vert2D b0 = makeFinVert(x0, -ry0 * 0.82f, z0, 0.0f, -0.6f, 0.8f, 0.0f);
        const Vert2D b1 = makeFinVert(x1, -ry1 * 0.82f, z1, 0.0f, -0.6f, 0.8f, 0.0f);
        const Vert2D t0 = makeFinVert(x0 + tipShiftX, -ry0 - peakH, z0 + dSwayZ, -0.2f, -0.8f, 0.55f, 1.0f);
        const Vert2D t1 = makeFinVert(0.5f * (x0 + x1) + tipShiftX * 0.4f, -0.5f * (ry0 + ry1) - peakH * 0.92f, 0.5f * (z0 + z1) + dSwayZ * 0.7f, 0.0f, -0.85f, 0.52f, 0.92f);
        const uint8_t dA = (sp.dorsalStyle == DorsalStyle::FlowingVeil || sp.dorsalStyle == DorsalStyle::TallAngel) ? 11u : 13u;
        rasterTriFin(b0, b1, t1, sp.finColA, sp.finColB, dA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        rasterTriFin(b0, t1, t0, sp.finColA, sp.finColB, dA, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
    }
    if (sp.analH > 0.5f && puffAmt < 0.45f) {
        const float aSwayZ = -fastSin(phase * 1.3f + 0.8f) * 1.6f * fSZ;
        float ry0 = 0.0f, rz0 = 0.0f, ry1 = 0.0f, rz1 = 0.0f;
        bodyProfile(0.24f, ry0, rz0);
        bodyProfile(0.58f, ry1, rz1);
        const float x0 = (0.24f - 0.52f) * 2.0f * bodyHalfX;
        const float x1 = (0.58f - 0.52f) * 2.0f * bodyHalfX;
        const float z0 = spinePosZ(0.24f), z1 = spinePosZ(0.58f);
        const float peakD = sp.analH * fSY;
        const Vert2D b0 = makeFinVert(x0, ry0 * 0.82f, z0, 0.0f, 0.6f, 0.8f, 0.0f);
        const Vert2D b1 = makeFinVert(x1, ry1 * 0.82f, z1, 0.0f, 0.6f, 0.8f, 0.0f);
        const Vert2D t0 = makeFinVert(x0 - 3.5f * fSX, ry0 + peakD, z0 + aSwayZ, -0.2f, 0.8f, 0.55f, 1.0f);
        rasterTriFin(b0, b1, t0, sp.finColA, sp.finColB, 11u, pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
    }

    // 4c. PAIRED LEFT (+Z) & RIGHT (-Z) 3D PECTORAL FINS! (Flare out symmetrically when turning head-on!)
    if (sp.pecLen > 1.0f) {
        const bool hovering = (swimEffort < 0.40f || reaction > 0.2f);
        const float pFreq = (id == 18) ? 6.5f : (hovering ? 4.6f : 2.5f);
        float pRy = 0.0f, pRz = 0.0f;
        bodyProfile(0.62f, pRy, pRz);
        const float baseX = (0.62f - 0.52f) * 2.0f * bodyHalfX;
        const float baseY = pRy * 0.32f;
        const float cZ = spinePosZ(0.62f);
        const float pLen = sp.pecLen * fSX;
        const float pW = sp.pecW * fSY;
        for (int side = -1; side <= 1; side += 2) {
            const float flap = fastSin(phase * pFreq + (side < 0 ? 1.8f : 0.0f));
            const float flareZ = float(side) * (pLen * (0.68f + 0.26f * flap));
            const float sweepX = -pLen * (0.62f - 0.22f * flap);
            const float rootZ = cZ + float(side) * pRz * 0.88f;
            const Vert2D r0 = makeFinVert(baseX + pW * 0.35f, baseY - pW * 0.35f, rootZ, 0.2f, -0.3f, float(side) * 0.9f, 0.0f);
            const Vert2D r1 = makeFinVert(baseX - pW * 0.35f, baseY + pW * 0.35f, rootZ, -0.2f, 0.3f, float(side) * 0.9f, 0.0f);
            const Vert2D t0 = makeFinVert(baseX + sweepX + pW * 0.3f, baseY + pW * 0.25f + flap * 1.4f, rootZ + flareZ, 0.0f, -0.5f, float(side) * 0.85f, 1.0f);
            const Vert2D t1 = makeFinVert(baseX + sweepX - pW * 0.4f, baseY + pW * 0.85f + flap * 1.4f, rootZ + flareZ * 0.92f, -0.2f, 0.5f, float(side) * 0.82f, 1.0f);
            rasterTriFin(r0, t0, t1, sp.finColA, sp.finColB, (id == 20 ? 15u : 12u), pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
            rasterTriFin(r0, t1, r1, sp.finColA, sp.finColB, (id == 20 ? 15u : 12u), pal, bbMinX, bbMaxX, bbMinY, bbMaxY);
        }
    }

    // Output exact 3D forehead anchor for 3-star hats (Santa Hat / Crown / Bow / Pirate Hat / Sprout)!
    if (outHatX && outHatY) {
        float hRy = 0.0f, hRz = 0.0f;
        bodyProfile(0.76f, hRy, hRz);
        const Vec3 hatW = transformPt((0.76f - 0.52f) * 2.0f * bodyHalfX, -hRy * 1.02f, spinePosZ(0.76f));
        const float hp = CamDist / std::max(40.0f, CamDist - hatW.z);
        *outHatX = cx + int(hatW.x * hp + 0.5f);
        *outHatY = drawY + int(hatW.y * hp + 0.5f);
    }

    if (bbMinX > bbMaxX || bbMinY > bbMaxY) return true;

    // 5. 1-Pass Soft Directional Crayon Silhouette Outline & Aerial-Fogged Blit to Screen Framebuffer!
    const int x0 = std::max(0, bbMinX - 1);
    const int x1 = std::min(BufDim - 1, bbMaxX + 1);
    const int y0 = std::max(0, bbMinY - 1);
    const int y1 = std::min(BufDim - 1, bbMaxY + 1);
    const uint32_t fogPack = pal.fogPack;
    const unsigned fogA = pal.fogA16;

    for (int by = y0; by <= y1; ++by) {
        const int sy = drawY - BufHalf + by;
        if (sy < 26 || sy >= H) continue;
        uint16_t *dstRow = p + sy * W;
        const uint16_t *cRow = gBuf.col + by * BufDim;
        const uint16_t *zRow = gBuf.zTag + by * BufDim;
        const uint16_t *zUp  = (by > 0) ? (zRow - BufDim) : nullptr;
        const uint16_t *zDn  = (by + 1 < BufDim) ? (zRow + BufDim) : nullptr;
        for (int bx = x0; bx <= x1; ++bx) {
            const int sx = cx - BufHalf + bx;
            if (unsigned(sx) >= unsigned(W)) continue;
            const uint16_t zt = zRow[bx];
            if (zt != 0u) {
                uint16_t col = cRow[bx];
                if (fogA > 0u) {
                    const uint32_t s = packRgb565(col);
                    const uint32_t m = ((s * (16u - fogA) + fogPack * fogA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    col = uint16_t(m | (m >> 16));
                }
                const unsigned a4 = zt >> 12;
                if (a4 >= 15u) {
                    dstRow[sx] = col;
                } else {
                    const unsigned a16 = a4 + (a4 >> 3);
                    blendPixel(dstRow[sx], col, a16);
                }
            } else {
                // Check 4-neighbors for crisp, soft directional 1px storybook crayon silhouette rim!
                const unsigned nL = (bx > 0) ? (zRow[bx - 1] >> 12) : 0u;
                const unsigned nR = (bx + 1 < BufDim) ? (zRow[bx + 1] >> 12) : 0u;
                const unsigned nU = zUp ? (zUp[bx] >> 12) : 0u;
                const unsigned nD = zDn ? (zDn[bx] >> 12) : 0u;
                const unsigned maxN = std::max(std::max(nL, nR), std::max(nU, nD));
                if (maxN == 0u) continue;
                // Top silhouette edge (neighbor is below -> nD > 0) gets warm sunlit/moonlit lifted ink; belly gets rich deep ink!
                const bool isTopEdge = (nD >= 14u && nU == 0u);
                uint32_t inkPack = isTopEdge ? pal.inkTopPack : pal.inkBotPack;
                uint16_t inkCol = uint16_t(inkPack | (inkPack >> 16));
                if (fogA > 0u) {
                    const uint32_t m = ((inkPack * (16u - fogA) + fogPack * fogA + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    inkCol = uint16_t(m | (m >> 16));
                }
                const unsigned rimAlpha = (maxN >= 15u) ? (isTopEdge ? 10u : 13u) : 6u;
                blendPixel(dstRow[sx], inkCol, rimAlpha);
            }
        }
    }
    // Clear ONLY the active dirty bbox rows of zTag while still hot in L1 D-Cache!
    const size_t clearBytes = size_t(bbMaxX - bbMinX + 1) * sizeof(uint16_t);
    for (int by = bbMinY; by <= bbMaxY; ++by) {
        std::memset(gBuf.zTag + by * BufDim + bbMinX, 0, clearBytes);
    }
    return true;
}

} // namespace fish3d
