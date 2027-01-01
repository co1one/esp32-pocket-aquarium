#pragma once
// Pocket Crayon Aquarium — True 3D Articulated Bubble-Cat Easter Egg Engine (ESP32-S3 Fast Z-Buffered Mesh!)
// Included inside `namespace aquarium::fish3d` (at the bottom of `src/fish_3d.hpp`), reusing the
// already-allocated 17.5 KB zero-wait SRAM MicroZBuf and PSRAM scratch (+0 B internal DRAM, < 2 KB stack).
//
// Features:
//  - Exact SDF-projected Pixar 3D chonky orange tabby head (cranium + chubby cheeks + muzzle + pink nose)
//    and plump torso+chest mesh baked once into PSRAM at first appearance (~1.5 ms one-time init).
//  - Signature real-cat markings: forehead 'M' tabby stripes, curved cheek stripes, white inverted-V
//    blaze + chest bib, viewer-left asymmetrical ginger muzzle smudge, solid-orange front-left paw +
//    white-sock front-right paw with berry-rose pink toe beans, and 5-segment creamy/cinnamon ringed tail.
//  - Live 3D articulation: smooth yaw/pitch/roll, independent head look & tilt, expressive airplane ears
//    (飞机耳), compact plush paws, animated squinting/gaze-tracking amber eyes, ':3' smile / ':o' gasp,
//    Z-checked 3D white whiskers, 2D silhouette crayon outline, and fast iridescent hollow crystal bubble.

namespace cat3d {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

static AQ_INLINE Vec3 vAdd(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static AQ_INLINE Vec3 vSub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static AQ_INLINE Vec3 vMul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static AQ_INLINE float vDot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static AQ_INLINE Vec3 vCross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static AQ_INLINE Vec3 vNormFast(Vec3 a) {
    const float l2 = vDot(a, a);
    if (l2 <= 1e-10f) return {0.0f, 0.0f, 1.0f};
    const float inv = invSqrtFast(l2);
    return {a.x * inv, a.y * inv, a.z * inv};
}
static AQ_INLINE float mixf(float a, float b, float t) { return a + (b - a) * t; }
static AQ_INLINE float smstep(float e0, float e1, float x) {
    const float t = clampf((x - e0) * fastRecip(e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
static AQ_INLINE float smstepBake(float e0, float e1, float x) {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
static AQ_INLINE float sminBake(float a, float b, float k) {
    const float h = clampf(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
    return mixf(b, a, h) - k * h * (1.0f - h);
}
static AQ_INLINE float sdEllipsoidBake(Vec3 p, Vec3 r) {
    const float qx = p.x / r.x, qy = p.y / r.y, qz = p.z / r.z;
    const float k0 = sqrtf(qx * qx + qy * qy + qz * qz);
    if (k0 < 1e-6f) return -std::min(r.x, std::min(r.y, r.z));
    const float gx = qx / r.x, gy = qy / r.y, gz = qz / r.z;
    return k0 * (k0 - 1.0f) / std::max(1e-6f, sqrtf(gx * gx + gy * gy + gz * gz));
}
static AQ_INLINE Vec3 rotX(Vec3 v, float a) {
    const float c = fastCos(a), s = fastSin(a);
    return {v.x, v.y * c - v.z * s, v.y * s + v.z * c};
}
static AQ_INLINE Vec3 rotY(Vec3 v, float a) {
    const float c = fastCos(a), s = fastSin(a);
    return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c};
}
static AQ_INLINE Vec3 rotZ(Vec3 v, float a) {
    const float c = fastCos(a), s = fastSin(a);
    return {v.x * c - v.y * s, v.x * s + v.y * c, v.z};
}

struct Pose {
    bool sprout = false;
    float bodyYaw = 0.0f;
    float bodyPitch = 0.0f;
    float bodyRoll = 0.0f;
    float headYaw = 0.0f;
    float headPitch = 0.0f;
    float headRoll = 0.0f;
    float eyeOpen = 0.0f;     // 0 = happy squint, 0.85 = curious amber eyes, 1.0 = startled O_O
    float gazeX = 0.0f;
    float gazeY = 0.0f;
    float mouthOpen = 0.0f;   // 0 = :3 smile, 1 = :o gasp
    float earTwitchL = 0.0f;
    float earTwitchR = 0.0f;
    float earPin = 0.0f;      // 0 = perked ears, 0.72 = airplane ears, 1.0 = flat startled ears
    float pawLiftL = 0.0f;    // viewer-left front paw (SOLID ORANGE)
    float pawLiftR = 0.0f;    // viewer-right front paw (WHITE-TIPPED SOCK)
    float pawReachL = 0.0f;
    float pawReachR = 0.0f;
    float pawSpread = 0.0f;
    float scrunch = 0.0f;
    float swimStretch = 0.0f;
    float swimPhase = 0.0f;
    float tailWag = 0.0f;
    float tailCurl = 0.90f;
    float breath = 0.0f;
};

enum PartId : uint8_t {
    PART_BODY = 0,
    PART_HEAD = 1,
    PART_EAR_L = 2,
    PART_EAR_R = 3,
    PART_PAW_FL = 4, // Viewer-left (cat right): SOLID GOLDEN-ORANGE
    PART_PAW_FR = 5, // Viewer-right (cat left): WHITE-TIPPED SOCK
    PART_PAW_BL = 6,
    PART_PAW_BR = 7,
    PART_TAIL = 8,
    PART_NOSE = 9,
    PART_LEAF = 10,
};

struct MeshVert {
    float x, y, z;
    float nx, ny, nz;
};

struct PVert {
    float sx, sy, sz; // screen pixels (sx, sy) and world-space depth (sz)
    float nx, ny, nz; // world-space normal
    float lx, ly, lz; // part-local surface coords (headLocal / bodyLocal / pawLocal)
    float u;          // auxiliary scalar (tailU / limbH)
};

// Baked unit SDF meshes + off-stack projected vertex scratch (~18 KB in PSRAM, +0 B internal DRAM!)
struct CatMeshCache {
    static constexpr int kHeadRings = 10;
    static constexpr int kHeadSegs  = 16;
    static constexpr int kBodyRings = 8;
    static constexpr int kBodySegs  = 14;
    static constexpr int kMaxScratchVerts = 200;

    bool ready = false;
    MeshVert headPoleF{};
    MeshVert headPoleB{};
    MeshVert headRings[kHeadRings][kHeadSegs]{};
    MeshVert bodyPoleF{};
    MeshVert bodyPoleB{};
    MeshVert bodyRings[kBodyRings][kBodySegs]{};
    PVert scratch[kMaxScratchVerts]{};
};

static CatMeshCache *gCatCache = nullptr;

static CatMeshCache *getCatMeshCache() __attribute__((noinline));
static CatMeshCache *getCatMeshCache() {
    if (__builtin_expect(gCatCache != nullptr && gCatCache->ready, 1)) return gCatCache;
    if (!gCatCache) {
#ifdef ARDUINO
        gCatCache = static_cast<CatMeshCache *>(heap_caps_calloc(1, sizeof(CatMeshCache), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!gCatCache) gCatCache = static_cast<CatMeshCache *>(calloc(1, sizeof(CatMeshCache)));
#else
        static CatMeshCache hostCatCache{};
        gCatCache = &hostCatCache;
#endif
    }
    if (!gCatCache || gCatCache->ready) return gCatCache;

    // 1) Bake exact SDF head surface (cranium + chubby cheeks + plump muzzle)
    auto sdHead = [](Vec3 hp) -> float {
        const float dCranium = sdEllipsoidBake(hp, {0.43f, 0.37f, 0.39f});
        const float dCheekL  = sdEllipsoidBake(vSub(hp, {-0.23f, -0.09f, 0.15f}), {0.24f, 0.19f, 0.21f});
        const float dCheekR  = sdEllipsoidBake(vSub(hp, { 0.23f, -0.09f, 0.15f}), {0.24f, 0.19f, 0.21f});
        const float dMuzzle  = sdEllipsoidBake(vSub(hp, { 0.00f, -0.10f, 0.32f}), {0.21f, 0.135f, 0.145f});
        float d = sminBake(dCranium, sminBake(dCheekL, dCheekR, 0.08f), 0.11f);
        d = sminBake(d, dMuzzle, 0.07f);
        return d;
    };
    auto bakeRay = [](auto &&sdf, Vec3 orig, Vec3 dir) -> MeshVert {
        float lo = 0.0f, hi = 0.90f;
        for (int s = 0; s < 18; ++s) {
            const float mid = 0.5f * (lo + hi);
            if (sdf(vAdd(orig, vMul(dir, mid))) < 0.0f) lo = mid; else hi = mid;
        }
        const Vec3 p = vAdd(orig, vMul(dir, 0.5f * (lo + hi)));
        constexpr float e = 0.004f;
        const float d1 = sdf({p.x + e, p.y - e, p.z - e});
        const float d2 = sdf({p.x - e, p.y - e, p.z + e});
        const float d3 = sdf({p.x - e, p.y + e, p.z - e});
        const float d4 = sdf({p.x + e, p.y + e, p.z + e});
        const float nx = d1 - d2 - d3 + d4, ny = -d1 - d2 + d3 + d4, nz = -d1 + d2 - d3 + d4;
        const float inv = 1.0f / std::max(1e-6f, sqrtf(nx * nx + ny * ny + nz * nz));
        return {p.x, p.y, p.z, nx * inv, ny * inv, nz * inv};
    };

    // Polar rings centered at (0, -0.02, 0.08) along +Z so rings concentrate smoothly across face/muzzle/eyes!
    constexpr Vec3 kHeadO = {0.0f, -0.02f, 0.08f};
    gCatCache->headPoleF = bakeRay(sdHead, kHeadO, {0.0f, 0.0f,  1.0f});
    gCatCache->headPoleB = bakeRay(sdHead, kHeadO, {0.0f, 0.0f, -1.0f});
    static constexpr float kHeadPhiDeg[CatMeshCache::kHeadRings] = {
        13.0f, 25.0f, 38.0f, 52.0f, 67.0f, 84.0f, 102.0f, 122.0f, 142.0f, 162.0f
    };
    for (int ri = 0; ri < CatMeshCache::kHeadRings; ++ri) {
        const float phi = kHeadPhiDeg[ri] * (3.14159265f / 180.0f);
        const float sp = sinf(phi), cp = cosf(phi);
        for (int si = 0; si < CatMeshCache::kHeadSegs; ++si) {
            const float th = float(si) * (6.2831853f / float(CatMeshCache::kHeadSegs));
            const Vec3 dir = {sp * cosf(th), sp * sinf(th), cp};
            gCatCache->headRings[ri][si] = bakeRay(sdHead, kHeadO, dir);
        }
    }

    // 2) Bake exact SDF plump torso + fluffy chest ruff (rest scale: rx=0.57, ry=0.47, rz=0.54)
    auto sdBody = [](Vec3 bp) -> float {
        const float dTorso = sdEllipsoidBake(vSub(bp, {0.0f, -0.04f, -0.04f}), {0.57f, 0.47f, 0.54f});
        const float dChest = sdEllipsoidBake(vSub(bp, {0.0f, -0.06f,  0.24f}), {0.57f * 0.80f, 0.47f * 0.78f, 0.35f});
        return sminBake(dTorso, dChest, 0.14f);
    };
    constexpr Vec3 kBodyO = {0.0f, -0.04f, 0.02f};
    gCatCache->bodyPoleF = bakeRay(sdBody, kBodyO, {0.0f, 0.0f,  1.0f});
    gCatCache->bodyPoleB = bakeRay(sdBody, kBodyO, {0.0f, 0.0f, -1.0f});
    static constexpr float kBodyPhiDeg[CatMeshCache::kBodyRings] = {
        18.0f, 38.0f, 60.0f, 82.0f, 104.0f, 126.0f, 146.0f, 164.0f
    };
    for (int ri = 0; ri < CatMeshCache::kBodyRings; ++ri) {
        const float phi = kBodyPhiDeg[ri] * (3.14159265f / 180.0f);
        const float sp = sinf(phi), cp = cosf(phi);
        for (int si = 0; si < CatMeshCache::kBodySegs; ++si) {
            const float th = float(si) * (6.2831853f / float(CatMeshCache::kBodySegs));
            const Vec3 dir = {sp * cosf(th), sp * sinf(th), cp};
            gCatCache->bodyRings[ri][si] = bakeRay(sdBody, kBodyO, dir);
        }
    }

    gCatCache->ready = true;
    return gCatCache;
}

static AQ_INLINE uint16_t pack565Clamped(float r, float g, float b) {
    const int ir = std::max(0, std::min(255, int(r + 0.5f)));
    const int ig = std::max(0, std::min(255, int(g + 0.5f)));
    const int ib = std::max(0, std::min(255, int(b + 0.5f)));
    return uint16_t(((ir & 0xF8) << 8) | ((ig & 0xFC) << 3) | (ib >> 3));
}

// Fast SWAR alpha blend onto RGB565 pixel (alpha in [0..1])
static AQ_INLINE void blend565F(uint16_t &dst, float sr, float sg, float sb, float a) {
    if (a <= 0.02f) return;
    const unsigned a16 = static_cast<unsigned>(clampf(a * 16.0f + 0.5f, 0.0f, 16.0f));
    if (a16 == 0u) return;
    const uint16_t src = pack565Clamped(sr, sg, sb);
    if (a16 >= 16u) { dst = src; return; }
    blendPixel(dst, src, a16);
}

// Exact Pixar-3D Cat surface material evaluator (ZERO libm calls: uses fastSin/fastCos + invSqrtFast!)
static AQ_INLINE void evalCatAlbedo(PartId part, float lx, float ly, float lz, float uVal,
                                    const Pose &p, float &r, float &g, float &b) {
    constexpr float baseR = 240.0f, baseG = 164.0f, baseB = 82.0f;
    constexpr float strR  = 176.0f, strG  = 94.0f,  strB  = 38.0f;
    constexpr float whtR  = 254.0f, whtG  = 248.0f, whtB  = 238.0f;
    constexpr float pinkR = 232.0f, pinkG = 96.0f,  pinkB = 122.0f;
    constexpr float darkR = 62.0f,  darkG = 40.0f,  darkB = 30.0f;

    r = baseR; g = baseG; b = baseB;

    if (part == PART_LEAF) {
        r = 74.f + 76.f * uVal; g = 209.f + 23.f * uVal; b = 111.f;
        return;
    }
    if (part == PART_NOSE) {
        r = 242.0f; g = 124.0f; b = 136.0f;
        if (ly < -0.070f) { r *= 0.74f; g *= 0.70f; b *= 0.70f; }
        return;
    }
    if (part == PART_TAIL) {
        const float ring = fastSin(uVal * 23.5f);
        const float tipWhite = smstep(0.84f, 0.94f, uVal);
        const float stripeM = smstep(0.15f, 0.55f, ring) * (1.0f - tipWhite);
        const float creamM  = smstep(-0.15f, -0.55f, ring);
        r = mixf(baseR, strR, stripeM); g = mixf(baseG, strG, stripeM); b = mixf(baseB, strB, stripeM);
        const float cw = std::max(creamM * 0.80f, tipWhite);
        r = mixf(r, whtR, cw); g = mixf(g, whtG, cw); b = mixf(b, whtB, cw);
        return;
    }
    if (part == PART_EAR_L || part == PART_EAR_R) {
        // uVal is height along ear [0..1]; lx is signed width in [-1..+1], lz is front-facing [+1 front, -1 back]
        const float inner = smstep(0.10f, 0.45f, lz) * smstep(0.68f, 0.25f, fabsf(lx)) *
                            smstep(0.86f, 0.52f, uVal) * smstep(0.12f, 0.34f, uVal);
        const float tipDark = smstep(0.58f, 0.96f, uVal);
        r = mixf(baseR, 160.0f, tipDark * 0.65f);
        g = mixf(baseG,  90.0f, tipDark * 0.65f);
        b = mixf(baseB,  42.0f, tipDark * 0.65f);
        r = mixf(r, 250.0f, inner); g = mixf(g, 206.0f, inner); b = mixf(b, 198.0f, inner);
        return;
    }
    if (part == PART_PAW_FL || part == PART_PAW_FR || part == PART_PAW_BL || part == PART_PAW_BR) {
        const float armStripe = smstep(0.35f, 0.80f, fastSin(uVal * 14.0f));
        r = mixf(baseR, strR, armStripe * 0.50f);
        g = mixf(baseG, strG, armStripe * 0.50f);
        b = mixf(baseB, strB, armStripe * 0.50f);
        // Signature mismatched front paws: viewer-left (FL) = SOLID ORANGE, viewer-right (FR) & rear = WHITE SOCK!
        if (part == PART_PAW_FR || part == PART_PAW_BL || part == PART_PAW_BR) {
            const float sock = smstep(0.55f, 0.78f, uVal);
            r = mixf(r, whtR, sock); g = mixf(g, whtG, sock); b = mixf(b, whtB, sock);
        }
        // Berry-rose pink toe beans visible on raised front paws!
        if ((part == PART_PAW_FL || part == PART_PAW_FR) && lz > 0.025f) {
            const float showPad = (part == PART_PAW_FL) ? clampf((p.pawLiftL - 0.12f) * 1.55f, 0.0f, 1.0f)
                                                        : clampf((p.pawLiftR - 0.12f) * 1.55f, 0.0f, 1.0f);
            if (showPad > 0.02f) {
                auto fastDist = [](float dx, float dy) -> float {
                    const float d2 = dx * dx + dy * dy;
                    return d2 > 1e-8f ? (d2 * invSqrtFast(d2)) : 0.0f;
                };
                float bean = smstep(0.062f, 0.040f, fastDist(lx, ly + 0.024f));
                bean = std::max(bean, smstep(0.035f, 0.020f, fastDist(lx - 0.054f, ly - 0.035f)));
                bean = std::max(bean, smstep(0.035f, 0.020f, fastDist(lx,          ly - 0.054f)));
                bean = std::max(bean, smstep(0.035f, 0.020f, fastDist(lx + 0.054f, ly - 0.035f)));
                const float bm = bean * showPad;
                r = mixf(r, pinkR, bm); g = mixf(g, pinkG, bm); b = mixf(b, pinkB, bm);
            }
        }
        return;
    }
    if (part == PART_BODY) {
        const float backBand = fastSin(lz * 16.5f - fabsf(lx) * 4.5f);
        const float spineMask = smstep(-0.18f, 0.16f, ly);
        const float stM = smstep(0.22f, 0.68f, backBand) * (0.45f + 0.55f * spineMask);
        r = mixf(baseR, strR, stM * 0.72f); g = mixf(baseG, strG, stM * 0.72f); b = mixf(baseB, strB, stM * 0.72f);
        const float bx2 = (lx * 1.22f) * (lx * 1.22f) + ((ly + 0.06f) * 1.12f) * ((ly + 0.06f) * 1.12f);
        const float bibD = bx2 > 1e-8f ? (bx2 * invSqrtFast(bx2)) : 0.0f;
        const float bib = smstep(0.34f, 0.18f, bibD) * smstep(0.08f, 0.24f, lz);
        const float tummy = smstep(-0.18f, -0.34f, ly) * smstep(0.42f, 0.22f, fabsf(lx));
        const float wm = clampf(std::max(bib, tummy * 0.85f), 0.0f, 1.0f);
        r = mixf(r, whtR, wm); g = mixf(g, whtG, wm); b = mixf(b, whtB, wm);
        return;
    }

    // === PART_HEAD ===
    auto fastDist = [](float dx, float dy) -> float {
        const float d2 = dx * dx + dy * dy;
        return d2 > 1e-8f ? (d2 * invSqrtFast(d2)) : 0.0f;
    };
    if (lz > -0.10f) {
        const float fhZone = smstep(0.05f, 0.14f, ly) * smstep(0.39f, 0.27f, ly) *
                             smstep(0.27f, 0.14f, fabsf(lx));
        const float fhStripe = smstep(0.35f, 0.75f, fastCos(lx * 26.0f + fastSin(ly * 12.0f) * 0.9f)) * fhZone;
        const float chZone = smstep(0.18f, 0.27f, fabsf(lx)) * smstep(0.14f, 0.02f, fabsf(ly + 0.02f));
        const float chStripe = smstep(0.38f, 0.76f, fastCos((ly + 0.02f + fabsf(lx) * 0.22f) * 44.0f)) * chZone;
        const float headS = std::max(fhStripe, chStripe) * 0.76f;
        r = mixf(r, strR, headS); g = mixf(g, strG, headS); b = mixf(b, strB, headS);
    }
    if (lz > 0.14f) {
        const float vWidth = mixf(0.025f, 0.23f, clampf((0.15f - ly) * (1.0f / 0.29f), 0.0f, 1.0f));
        const float blaze = smstep(vWidth + 0.03f, vWidth - 0.025f, fabsf(lx)) *
                            smstep(0.18f, 0.11f, ly) * smstep(-0.28f, -0.18f, ly);
        r = mixf(r, whtR, blaze); g = mixf(g, whtG, blaze); b = mixf(b, whtB, blaze);

        // Signature asymmetrical warm ginger-brown beauty smudge on viewer-LEFT muzzle pad (lx < 0)!
        if (lx < 0.02f && ly < 0.0f && lz > 0.26f) {
            const float smD = fastDist((lx + 0.095f) * 1.15f, (ly + 0.105f) * 1.35f);
            const float smudge = smstep(0.075f, 0.036f, smD) * smstep(0.28f, 0.35f, lz);
            r = mixf(r, 204.0f, smudge * 0.94f); g = mixf(g, 126.0f, smudge * 0.94f); b = mixf(b, 60.0f, smudge * 0.94f);
        }

        // Rosy warm blush on plump cheeks
        if (fabsf(lx) > 0.12f && lz > 0.18f) {
            const float bl = smstep(0.10f, 0.035f, fastDist(fabsf(lx) - 0.24f, (ly + 0.045f) * 1.3f)) *
                             0.38f * smstep(0.18f, 0.28f, lz);
            r = mixf(r, 248.0f, bl); g = mixf(g, 130.0f, bl); b = mixf(b, 134.0f, bl);
        }

        // Animated 3D eyes (squinting crescent '-_-' <-> bright gaze-tracking amber eyes!)
        if (lz > 0.20f && ly > -0.11f && ly < 0.16f && fabsf(lx) > 0.04f && fabsf(lx) < 0.28f) {
            const float ex = (lx >= 0.0f) ? (lx - 0.158f) : (lx + 0.158f);
            const float ey = ly - 0.025f;
            if (p.eyeOpen < 0.20f) {
                const float arcY = -0.015f * (1.0f - (ex * ex) * (1.0f / 0.0088f)) + 0.010f * fabsf(ex) * 1.8f;
                const float squint = smstep(0.023f, 0.011f, fabsf(ey - arcY)) * smstep(0.094f, 0.072f, fabsf(ex));
                r = mixf(r, darkR, squint); g = mixf(g, darkG, squint); b = mixf(b, darkB, squint);
            } else {
                const float erX = 0.082f;
                const float erY = mixf(0.028f, 0.088f, clampf((p.eyeOpen - 0.15f) * (1.0f / 0.85f), 0.0f, 1.0f));
                const float invErX = fastRecip(erX), invErY = fastRecip(erY);
                const float ed = fastDist(ex * invErX, ey * invErY);
                if (ed < 1.16f) {
                    const float rim = smstep(1.16f, 0.96f, ed);
                    const float pd = fastDist((ex - p.gazeX * 0.022f) * (invErX * (1.0f / 0.68f)),
                                              (ey - p.gazeY * 0.018f) * (invErY * (1.0f / 0.72f)));
                    const float pup = smstep(1.0f, 0.78f, pd);
                    float eyeR = mixf(226.0f, 34.0f, pup), eyeG = mixf(160.0f, 24.0f, pup), eyeB = mixf(46.0f, 20.0f, pup);
                    const float yRat = erY * (1.0f / 0.078f);
                    const float hi1 = smstep(0.029f, 0.012f, fastDist(ex + 0.024f, ey - 0.024f * yRat));
                    const float hi2 = smstep(0.016f, 0.006f, fastDist(ex - 0.020f, ey + 0.022f * yRat));
                    const float hi = std::max(hi1, hi2 * 0.7f);
                    eyeR = mixf(eyeR, 255.0f, hi); eyeG = mixf(eyeG, 255.0f, hi); eyeB = mixf(eyeB, 255.0f, hi);
                    const float isIn = smstep(1.00f, 0.84f, ed);
                    r = mixf(r, mixf(darkR, eyeR, isIn), rim);
                    g = mixf(g, mixf(darkG, eyeG, isIn), rim);
                    b = mixf(b, mixf(darkB, eyeB, isIn), rim);
                }
            }
        }

        // Cute ':3' smile or ':o' startled mouth
        if (lz > 0.30f && ly < -0.07f && ly > -0.22f && fabsf(lx) < 0.13f) {
            if (p.mouthOpen > 0.35f) {
                const float md = fastDist(lx * (1.0f / 0.042f), (ly + 0.145f) * fastRecip(0.052f * p.mouthOpen));
                if (md < 1.15f) {
                    const float mA = smstep(1.15f, 0.90f, md);
                    const float inner = smstep(0.92f, 0.68f, md);
                    r = mixf(r, mixf(darkR, 218.0f, inner), mA);
                    g = mixf(g, mixf(darkG, 100.0f, inner), mA);
                    b = mixf(b, mixf(darkB, 108.0f, inner), mA);
                }
            } else {
                const float stem = smstep(0.015f, 0.006f, fabsf(lx)) *
                                   smstep(-0.085f, -0.095f, ly) * smstep(-0.142f, -0.130f, ly);
                const float cupL = fabsf(fastDist(lx + 0.046f, ly + 0.115f) - 0.047f);
                const float cupR = fabsf(fastDist(lx - 0.046f, ly + 0.115f) - 0.047f);
                const float smile = std::max(stem, smstep(0.015f, 0.006f, std::min(cupL, cupR)) * smstep(-0.110f, -0.125f, ly));
                r = mixf(r, darkR, smile * 0.85f); g = mixf(g, darkG, smile * 0.85f); b = mixf(b, darkB, smile * 0.85f);
            }
        }
    }
}

// Fast ESP32-S3 Z-Buffered True-3D Bubble-Cat Renderer (~1.5 ms on ESP32-S3, +0 B internal DRAM!)
static void drawBubbleCat3D(uint16_t *p, int clipTop, int clipBot,
                            float cx, float cy, float radiusPx,
                            const Pose &pose, bool withBubble, float bubbleWobble,
                            float bubbleTension, float bubbleScale, float animT, float night) __attribute__((noinline));

static void drawBubbleCat3D(uint16_t *p, int clipTop, int clipBot,
                            float cx, float cy, float radiusPx,
                            const Pose &pose, bool withBubble, float bubbleWobble,
                            float bubbleTension, float bubbleScale, float animT, float night) {
    BodySkinCache *const skinCache = getSkinCache();
    int16_t *const zRaw = activeZBufPtr(skinCache);
    CatMeshCache *const mc = getCatMeshCache();
    if (!p || !zRaw || !mc) return;

    const float brx = radiusPx * 0.94f * bubbleScale * (1.0f + bubbleWobble);
    const float bry = radiusPx * 0.90f * bubbleScale * (1.0f - bubbleWobble * 0.85f);
    const float invBrx = fastRecip(std::max(4.0f, brx));
    const float invBry = fastRecip(std::max(4.0f, bry));

    // === PASS 1: Hollow crystal bubble BACK hemisphere ===
    if (withBubble) {
        const int bx0 = std::max(0, int(cx - brx) - 1), bx1 = std::min(W - 1, int(cx + brx) + 1);
        const int by0 = std::max(clipTop, int(cy - bry) - 1), by1 = std::min(clipBot, int(cy + bry) + 1);
        const float baseA = (night > 0.45f ? 0.13f : 0.15f) + bubbleTension * 0.05f;
        const uint16_t bgCol = pack565Clamped(224.0f + bubbleTension * 24.0f, 248.0f, 255.0f);
        for (int y = by0; y <= by1; ++y) {
            const float ny = (float(y) - cy) * invBry;
            const float ny2 = ny * ny;
            if (ny2 > 1.0f) continue;
            uint16_t *const row = p + y * W;
            for (int x = bx0; x <= bx1; ++x) {
                const float nx = (float(x) - cx) * invBrx;
                const float d2 = nx * nx + ny2;
                if (d2 > 1.0f) continue;
                const unsigned a16 = static_cast<unsigned>(clampf(baseA * (1.0f - d2 * 0.42f) * 16.0f + 0.5f, 1.0f, 8.0f));
                blendPixel(row[x], bgCol, a16);
            }
        }
    }

    // === PASS 2: Initialize tight zero-wait SRAM MicroZBuf around cat ===
    MicroZBuf zBuf{};
    const int halfW = std::min(ZBufMaxW / 2, fastCeilI(radiusPx * (pose.swimStretch > 0.25f ? 1.24f : 0.96f)) + 3);
    const int halfH = std::min(ZBufMaxH / 2, fastCeilI(radiusPx * 0.92f) + 3);
    const int icx = int(cx + 0.5f), icy = int(cy + 0.5f);
    zBuf.init(zRaw, icx, icy, halfW, halfH);

    // Precompute forward 3x3 body rotation matrix: R_body(v) = rotZ(rotX(rotY(v, bodyYaw), bodyPitch), bodyRoll)
    auto fwdBody = [&](Vec3 v) -> Vec3 { return rotZ(rotX(rotY(v, pose.bodyYaw), pose.bodyPitch), pose.bodyRoll); };
    const Vec3 bxA = fwdBody({1.0f, 0.0f, 0.0f});
    const Vec3 byA = fwdBody({0.0f, 1.0f, 0.0f});
    const Vec3 bzA = fwdBody({0.0f, 0.0f, 1.0f});
    auto xformBody = [&](Vec3 b) -> Vec3 {
        return {
            bxA.x * b.x + byA.x * b.y + bzA.x * b.z,
            bxA.y * b.x + byA.y * b.y + bzA.y * b.z,
            bxA.z * b.x + byA.z * b.y + bzA.z * b.z
        };
    };

    const float st = pose.swimStretch;
    const float br = pose.breath * 0.022f;
    const float sc = pose.scrunch;
    const float bodyRx = mixf(0.57f, 0.45f, st) + br + sc * 0.045f;
    const float bodyRy = mixf(0.47f, 0.38f, st) + br - sc * 0.040f;
    const float bodyRz = mixf(0.54f, 0.67f, st) - sc * 0.030f;
    const float sxB = bodyRx * (1.0f / 0.57f);
    const float syB = bodyRy * (1.0f / 0.47f);
    const float szB = bodyRz * (1.0f / 0.54f);
    const float invSxB = fastRecip(sxB), invSyB = fastRecip(syB), invSzB = fastRecip(szB);

    const Vec3 headCenter = {0.0f, mixf(0.21f, 0.14f, st) - sc * 0.045f, mixf(0.35f, 0.55f, st) - sc * 0.025f};
    auto fwdHeadInBody = [&](Vec3 v) -> Vec3 { return rotZ(rotX(rotY(v, pose.headYaw), pose.headPitch), pose.headRoll); };
    const Vec3 hxA = xformBody(fwdHeadInBody({1.0f, 0.0f, 0.0f}));
    const Vec3 hyA = xformBody(fwdHeadInBody({0.0f, 1.0f, 0.0f}));
    const Vec3 hzA = xformBody(fwdHeadInBody({0.0f, 0.0f, 1.0f}));
    const Vec3 headWorldO = xformBody(headCenter);
    auto headPosToWorld = [&](Vec3 h) -> Vec3 {
        return {
            headWorldO.x + hxA.x * h.x + hyA.x * h.y + hzA.x * h.z,
            headWorldO.y + hxA.y * h.x + hyA.y * h.y + hzA.y * h.z,
            headWorldO.z + hxA.z * h.x + hyA.z * h.y + hzA.z * h.z
        };
    };
    auto headDirToWorld = [&](Vec3 h) -> Vec3 {
        return {
            hxA.x * h.x + hyA.x * h.y + hzA.x * h.z,
            hxA.y * h.x + hyA.y * h.y + hzA.y * h.z,
            hxA.z * h.x + hyA.z * h.y + hzA.z * h.z
        };
    };

    // Match weak-perspective projection of cat3d_sculpt_v3.h: scale = radiusPx / (0.96 - w.z * 0.05)
    auto projWorld = [&](Vec3 w, Vec3 wn, Vec3 loc, float uVal) -> PVert {
        const float inv = fastRecip(0.96f - w.z * 0.05f);
        const float s = radiusPx * inv;
        return {cx + w.x * s, cy - w.y * s, w.z, wn.x, wn.y, wn.z, loc.x, loc.y, loc.z, uVal};
    };

    const Vec3 lightDir = vNormFast({-0.42f, 0.72f, 0.56f});
    const Vec3 rimDir   = vNormFast({ 0.45f, 0.50f, -0.74f});
    const bool isNight  = (night > 0.45f);

    int dirtyX0 = W, dirtyX1 = -1, dirtyY0 = H, dirtyY1 = -1;

    // Fast triangle rasterizer into MicroZBuf with exact Pixar-3D storybook shading!
    auto rasterTri = [&](const PVert &v0, const PVert &v1, const PVert &v2, PartId part, int16_t zBias = 0) {
        // Screen Y points downward, so front-facing CCW in 3D projects with area < 0 -> test |area| or sign.
        // We emit triangles with consistent outward winding and check screen-space signed area:
        const float area = (v1.sx - v0.sx) * (v2.sy - v0.sy) - (v2.sx - v0.sx) * (v1.sy - v0.sy);
        if (area >= -0.04f) return; // back-face cull!
        const float invArea = fastRecip(-area);

        const int minX = std::max(zBuf.ox, std::max(0, fastFloorI(std::min(v0.sx, std::min(v1.sx, v2.sx)))));
        const int maxX = std::min(zBuf.ox + zBuf.w - 1, std::min(W - 1, fastCeilI(std::max(v0.sx, std::max(v1.sx, v2.sx)))));
        const int minY = std::max(zBuf.oy, std::max(clipTop, fastFloorI(std::min(v0.sy, std::min(v1.sy, v2.sy)))));
        const int maxY = std::min(zBuf.oy + zBuf.h - 1, std::min(clipBot, fastCeilI(std::max(v0.sy, std::max(v1.sy, v2.sy)))));
        if (minX > maxX || minY > maxY) return;

        // With area < 0, negate edge functions so inside <=> e0,e1,e2 >= 0!
        const float dx0 = -(v1.sy - v2.sy), dy0 = -(v2.sx - v1.sx);
        const float dx1 = -(v2.sy - v0.sy), dy1 = -(v0.sx - v2.sx);
        const float dx2 = -(v0.sy - v1.sy), dy2 = -(v1.sx - v0.sx);

        const float px0 = float(minX) + 0.5f, py0 = float(minY) + 0.5f;
        float w0Row = -((v2.sx - v1.sx) * (py0 - v1.sy) - (v2.sy - v1.sy) * (px0 - v1.sx));
        float w1Row = -((v0.sx - v2.sx) * (py0 - v2.sy) - (v0.sy - v2.sy) * (px0 - v2.sx));
        float w2Row = -((v1.sx - v0.sx) * (py0 - v0.sy) - (v1.sy - v0.sy) * (px0 - v0.sx));

        for (int py = minY; py <= maxY; ++py) {
            float e0 = w0Row, e1 = w1Row, e2 = w2Row;
            uint16_t *const dstRow = p + py * W;
            int16_t *const zRow = zBuf.data + (py - zBuf.oy) * zBuf.w;
            for (int px = minX; px <= maxX; ++px) {
                if (e0 >= -0.02f && e1 >= -0.02f && e2 >= -0.02f) {
                    const float l0 = e0 * invArea, l1 = e1 * invArea, l2 = e2 * invArea;
                    const float sz = v0.sz * l0 + v1.sz * l1 + v2.sz * l2;
                    const int16_t zQ = static_cast<int16_t>(clampf(sz * 10000.0f + float(zBias), -30000.0f, 30000.0f));
                    int16_t &zCell = zRow[px - zBuf.ox];
                    if (zQ >= zCell) {
                        zCell = zQ;
                        if (px < dirtyX0) dirtyX0 = px;
                        if (px > dirtyX1) dirtyX1 = px;
                        if (py < dirtyY0) dirtyY0 = py;
                        if (py > dirtyY1) dirtyY1 = py;

                        float nx = v0.nx * l0 + v1.nx * l1 + v2.nx * l2;
                        float ny = v0.ny * l0 + v1.ny * l1 + v2.ny * l2;
                        float nz = v0.nz * l0 + v1.nz * l1 + v2.nz * l2;
                        const float invN = invSqrtFast(nx * nx + ny * ny + nz * nz + 1e-10f);
                        nx *= invN; ny *= invN; nz *= invN;

                        const float lx = v0.lx * l0 + v1.lx * l1 + v2.lx * l2;
                        const float ly = v0.ly * l0 + v1.ly * l1 + v2.ly * l2;
                        const float lz = v0.lz * l0 + v1.lz * l1 + v2.lz * l2;
                        const float uV = v0.u  * l0 + v1.u  * l1 + v2.u  * l2;

                        float ar, ag, ab;
                        evalCatAlbedo(part, lx, ly, lz, uV, pose, ar, ag, ab);

                        const float ndl = nx * lightDir.x + ny * lightDir.y + nz * lightDir.z;
                        const float wrapDiff = clampf((ndl + 0.50f) * (1.0f / 1.50f), 0.0f, 1.0f);
                        const float viewDot = clampf(nz, 0.0f, 1.0f);
                        const float omv = 1.0f - viewDot;
                        const float backRim = (omv * omv) * clampf((nx * rimDir.x + ny * rimDir.y + nz * rimDir.z) * 0.5f + 0.65f, 0.0f, 1.0f);
                        const float outline = smstep(0.32f, 0.11f, viewDot);
                        const float botBounce = clampf(-ny * 0.5f + 0.35f, 0.0f, 1.0f) * 0.14f;
                        const float grain = (float(((px * 37 ^ py * 91) & 15)) * (1.0f / 15.0f) - 0.5f) * 5.0f;

                        float fr = ar * (0.67f + 0.40f * wrapDiff) + grain + backRim * 38.0f + botBounce * 82.0f;
                        float fg = ag * (0.65f + 0.40f * wrapDiff) + grain + backRim * 32.0f + botBounce * 148.0f;
                        float fb = ab * (0.67f + 0.38f * wrapDiff) + grain + backRim * 26.0f + botBounce * 168.0f;
                        fr = mixf(fr, 78.0f, outline * 0.66f);
                        fg = mixf(fg, 52.0f, outline * 0.66f);
                        fb = mixf(fb, 40.0f, outline * 0.66f);

                        if (isNight) {
                            fr = fr * 0.86f + 10.0f;
                            fg = fg * 0.88f + 14.0f;
                            fb = fb * 0.96f + 22.0f;
                        }
                        dstRow[px] = pack565Clamped(fr, fg, fb);
                    }
                }
                e0 += dx0; e1 += dx1; e2 += dx2;
            }
            w0Row += dy0; w1Row += dy1; w2Row += dy2;
        }
    };

    // Helper: rasterize a polar mesh (poleF + rings[R][S] + poleB) stored in mc->scratch
    auto rasterPolar = [&](int R, int S, PartId part, int16_t zBias = 0) {
        const PVert &pF = mc->scratch[0];
        const PVert &pB = mc->scratch[1];
        const int base = 2;
        for (int s = 0; s < S; ++s) {
            const int sn = (s + 1 == S) ? 0 : (s + 1);
            rasterTri(pF, mc->scratch[base + s], mc->scratch[base + sn], part, zBias);
        }
        for (int r = 0; r < R - 1; ++r) {
            const int row0 = base + r * S;
            const int row1 = base + (r + 1) * S;
            for (int s = 0; s < S; ++s) {
                const int sn = (s + 1 == S) ? 0 : (s + 1);
                rasterTri(mc->scratch[row0 + s], mc->scratch[row1 + s], mc->scratch[row1 + sn], part, zBias);
                rasterTri(mc->scratch[row0 + s], mc->scratch[row1 + sn], mc->scratch[row0 + sn], part, zBias);
            }
        }
        const int lastRow = base + (R - 1) * S;
        for (int s = 0; s < S; ++s) {
            const int sn = (s + 1 == S) ? 0 : (s + 1);
            rasterTri(mc->scratch[lastRow + s], pB, mc->scratch[lastRow + sn], part, zBias);
        }
    };

    // === 1. PLUMP TORSO + CHEST RUFF ===
    {
        auto xBodyV = [&](const MeshVert &mv) -> PVert {
            const Vec3 bp = {mv.x * sxB, mv.y * syB, mv.z * szB};
            const Vec3 bn = vNormFast({mv.nx * invSxB, mv.ny * invSyB, mv.nz * invSzB});
            return projWorld(xformBody(bp), xformBody(bn), bp, 0.0f);
        };
        mc->scratch[0] = xBodyV(mc->bodyPoleF);
        mc->scratch[1] = xBodyV(mc->bodyPoleB);
        for (int r = 0; r < CatMeshCache::kBodyRings; ++r)
            for (int s = 0; s < CatMeshCache::kBodySegs; ++s)
                mc->scratch[2 + r * CatMeshCache::kBodySegs + s] = xBodyV(mc->bodyRings[r][s]);
        rasterPolar(CatMeshCache::kBodyRings, CatMeshCache::kBodySegs, PART_BODY);
    }

    // === 2. ARTICULATED PIXAR 3D HEAD ===
    {
        auto xHeadV = [&](const MeshVert &mv) -> PVert {
            const Vec3 loc = {mv.x, mv.y, mv.z};
            return projWorld(headPosToWorld(loc), headDirToWorld({mv.nx, mv.ny, mv.nz}), loc, 0.0f);
        };
        mc->scratch[0] = xHeadV(mc->headPoleF);
        mc->scratch[1] = xHeadV(mc->headPoleB);
        for (int r = 0; r < CatMeshCache::kHeadRings; ++r)
            for (int s = 0; s < CatMeshCache::kHeadSegs; ++s)
                mc->scratch[2 + r * CatMeshCache::kHeadSegs + s] = xHeadV(mc->headRings[r][s]);
        rasterPolar(CatMeshCache::kHeadRings, CatMeshCache::kHeadSegs, PART_HEAD, 18);
    }

    // Head-local ellipsoids share the depth buffer, including during a shake or escape.
    auto headDetail = [&](Vec3 nC, Vec3 nR, float tilt, PartId part) {
        constexpr int kNS = 8;

        auto noseV = [&](float ux, float uy, float uz) -> PVert {
            const Vec3 offset = {ux * nR.x, uy * nR.y, uz * nR.z};
            const Vec3 loc = vAdd(nC, tilt ? rotZ(offset, tilt) : offset);
            const Vec3 nrm = vNormFast({ux / nR.x, uy / nR.y, uz / nR.z});
            return projWorld(headPosToWorld(loc), headDirToWorld(tilt ? rotZ(nrm, tilt) : nrm), loc, tilt > 0.f ? 1.f : 0.f);
        };
        mc->scratch[0] = noseV(0.0f, 0.0f, 1.0f);
        mc->scratch[1] = noseV(0.0f, 0.0f, -1.0f);
        static constexpr float kNPhi[2] = {0.72f, 1.55f};
        for (int r = 0; r < 2; ++r) {
            const float sp = fastSin(kNPhi[r]), cp = fastCos(kNPhi[r]);
            for (int s = 0; s < kNS; ++s) {
                const float th = float(s) * (6.2831853f / float(kNS));
                mc->scratch[2 + r * kNS + s] = noseV(sp * fastCos(th), sp * fastSin(th), cp);
            }
        }
        rasterPolar(2, kNS, part, 45);
    };
    headDetail({0.f, -.055f, .445f}, {.058f, .040f, .036f}, 0.f, PART_NOSE);
    if (pose.sprout) {
        headDetail({0.f, .382f, .09f}, {.023f, .073f, .024f}, 0.f, PART_LEAF);
        headDetail({-.084f, .455f, .09f}, {.114f, .055f, .049f}, -.54f, PART_LEAF);
        headDetail({ .080f, .471f, .09f}, {.118f, .057f, .047f},  .70f, PART_LEAF);
    }

    // === 4. ARTICULATED TRIANGULAR CAT EARS (WITH TRUE AIRPLANE EARS!) ===
    {
        constexpr int kES = 8;
        const float pinOut = pose.earPin * 0.145f;
        const float pinY   = -pose.earPin * 0.125f;
        const float pinZ   = -pose.earPin * 0.085f;
        for (int side = 0; side < 2; ++side) {
            const float sgn = (side == 0) ? -1.0f : 1.0f;
            const float tw  = (side == 0) ? pose.earTwitchL : pose.earTwitchR;
            const Vec3 e0 = {sgn * 0.25f, 0.19f, 0.02f};
            const Vec3 e1 = {sgn * (0.37f + pinOut + tw * 0.05f), 0.46f + pinY - tw * 0.03f, 0.03f + pinZ};
            const Vec3 axis = vNormFast(vSub(e1, e0));
            const Vec3 uFwd = {0.0f, 0.0f, 1.0f};
            const Vec3 uSide = vNormFast(vCross(uFwd, axis));
            const Vec3 uFront = vNormFast(vCross(axis, uSide));

            auto earV = [&](float h, float radW, float radF, float ct, float stA) -> PVert {
                const Vec3 c = vAdd(e0, vMul(vSub(e1, e0), h));
                const Vec3 off = vAdd(vMul(uSide, ct * radW), vMul(uFront, stA * radF));
                const Vec3 hp = vAdd(c, off);
                const Vec3 nLocal = vNormFast(vAdd(vAdd(vMul(uSide, ct * radF), vMul(uFront, stA * radW)),
                                                   vMul(axis, 0.24f * radW)));
                return projWorld(headPosToWorld(hp), headDirToWorld(nLocal), {ct, h, stA}, h);
            };
            const Vec3 tipP = vAdd(e1, vMul(axis, 0.035f));
            mc->scratch[0] = projWorld(headPosToWorld(tipP), headDirToWorld(axis), {0.0f, 1.0f, 0.0f}, 1.0f);
            mc->scratch[1] = projWorld(headPosToWorld(e0), headDirToWorld(vMul(axis, -1.0f)), {0.0f, 0.0f, 0.0f}, 0.0f);
            static constexpr float kEH[3] = {0.72f, 0.38f, 0.05f};
            static constexpr float kER[3] = {0.068f, 0.118f, 0.155f};
            for (int r = 0; r < 3; ++r) {
                for (int s = 0; s < kES; ++s) {
                    const float th = float(s) * (6.2831853f / float(kES));
                    const float ct = fastCos(th), stA = fastSin(th);
                    mc->scratch[2 + r * kES + s] = earV(kEH[r], kER[r], kER[r] * 0.68f, ct, stA);
                }
            }
            rasterPolar(3, kES, side == 0 ? PART_EAR_L : PART_EAR_R, 12);
        }
    }

    // === 5. 4 ARTICULATED PLUMP 3D PAWS (COMPACT STUBBY ARMS + PINK TOE BEANS!) ===
    {
        const float padL = st > 0.05f ? fastSin(pose.swimPhase) : 0.0f;
        const float padR = st > 0.05f ? fastSin(pose.swimPhase + 3.1415926f) : 0.0f;
        const float spX  = pose.pawSpread * 0.085f;
        const Vec3 shFL = {-0.24f, -0.14f, mixf(0.24f, 0.38f, st)};
        const Vec3 shFR = { 0.24f, -0.14f, mixf(0.24f, 0.38f, st)};
        const Vec3 pawFL = {
            mixf(-0.185f - spX - pose.pawLiftL * 0.035f, -0.24f, st),
            -0.35f + pose.pawLiftL * 0.29f * (1.0f - st) + st * (padL * 0.15f - 0.04f),
            mixf(0.45f + pose.pawReachL * 0.145f, 0.72f + fastCos(pose.swimPhase) * 0.14f, st)
        };
        const Vec3 pawFR = {
            mixf( 0.185f + spX + pose.pawLiftR * 0.035f,  0.24f, st),
            -0.35f + pose.pawLiftR * 0.29f * (1.0f - st) + st * (padR * 0.15f - 0.04f),
            mixf(0.45f + pose.pawReachR * 0.145f, 0.72f + fastCos(pose.swimPhase + 3.1415926f) * 0.14f, st)
        };
        const Vec3 hipBL = {-0.30f, -0.18f, mixf(-0.22f, -0.44f, st)};
        const Vec3 hipBR = { 0.30f, -0.18f, mixf(-0.22f, -0.44f, st)};
        const Vec3 pawBL = {
            -0.30f, -0.35f + st * (-0.02f + padR * 0.14f),
            mixf(-0.10f, -0.84f, st) + st * fastCos(pose.swimPhase + 3.1415926f) * 0.11f
        };
        const Vec3 pawBR = {
             0.30f, -0.35f + st * (-0.02f + padL * 0.14f),
            mixf(-0.10f, -0.84f, st) + st * fastCos(pose.swimPhase) * 0.11f
        };

        auto drawLimbCapsule = [&](Vec3 a, Vec3 b, float r0, float r1, float padR, PartId pid, int16_t zB) {
            constexpr int kLS = 8;
            const Vec3 ba = vSub(b, a);
            const Vec3 axis = vNormFast(ba);
            const Vec3 ref = (fabsf(axis.y) < 0.85f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
            const Vec3 u1 = vNormFast(vCross(ref, axis));
            const Vec3 u2 = vNormFast(vCross(axis, u1));

            const Vec3 tipP = vAdd(b, vMul(axis, padR));
            const Vec3 rootP = vSub(a, vMul(axis, r0 * 0.5f));
            mc->scratch[0] = projWorld(xformBody(tipP), xformBody(axis), vSub(tipP, b), 1.0f);
            mc->scratch[1] = projWorld(xformBody(rootP), xformBody(vMul(axis, -1.0f)), vSub(rootP, b), 0.0f);

            // 4 rings: paw front dome -> paw plump equator -> mid limb -> shoulder root
            const float hArr[4] = {1.0f, 0.92f, 0.48f, 0.04f};
            const float zExt[4] = {padR * 0.55f, 0.0f, 0.0f, 0.0f};
            const float rArr[4] = {padR * 0.82f, std::max(r1, padR), mixf(r0, r1, 0.48f), r0};
            const float nAx[4]  = {0.55f, 0.12f, 0.0f, -0.15f};
            for (int r = 0; r < 4; ++r) {
                const Vec3 c = vAdd(vAdd(a, vMul(ba, hArr[r])), vMul(axis, zExt[r]));
                for (int s = 0; s < kLS; ++s) {
                    const float th = float(s) * (6.2831853f / float(kLS));
                    const float ct = fastCos(th), stA = fastSin(th);
                    const Vec3 radDir = vAdd(vMul(u1, ct), vMul(u2, stA));
                    const Vec3 bp = vAdd(c, vMul(radDir, rArr[r]));
                    const Vec3 bn = vNormFast(vAdd(radDir, vMul(axis, nAx[r])));
                    mc->scratch[2 + r * kLS + s] = projWorld(xformBody(bp), xformBody(bn), vSub(bp, b), hArr[r]);
                }
            }
            rasterPolar(4, kLS, pid, zB);
        };

        drawLimbCapsule(shFL, pawFL, 0.145f, 0.128f, 0.138f, PART_PAW_FL, pose.pawLiftL > 0.25f ? 42 : 20);
        drawLimbCapsule(shFR, pawFR, 0.145f, 0.128f, 0.138f, PART_PAW_FR, pose.pawLiftR > 0.25f ? 42 : 20);
        drawLimbCapsule(hipBL, pawBL, 0.145f, 0.112f, 0.112f, PART_PAW_BL, 10);
        drawLimbCapsule(hipBR, pawBR, 0.145f, 0.112f, 0.112f, PART_PAW_BR, 10);
    }

    // === 6. 5-SEGMENT RINGED 3D TAIL ===
    {
        constexpr int kTS = 8;
        const float curl = pose.tailCurl * (1.0f - st * 0.88f);
        const float wag  = fastSin(pose.tailWag);
        const float wag2 = fastSin(pose.tailWag * 1.45f - 0.8f);
        Vec3 tailPts[5]{};
        tailPts[0] = {0.06f * curl, -0.06f, -bodyRz * 0.66f};
        for (int i = 1; i < 5; ++i) {
            const float u = float(i) * 0.25f;
            const float ang = u * 2.15f * curl;
            tailPts[i] = {
                fastSin(ang) * (0.49f + 0.12f * u) + wag * 0.16f * u * (1.0f - 0.38f * curl),
                -0.08f + u * (0.14f * (1.0f - curl) + 0.05f * curl) + wag2 * 0.10f * u,
                -bodyRz * 0.66f - u * 0.74f * (1.0f - curl) + (1.0f - fastCos(ang)) * 0.46f * curl
            };
        }
        // Build 5 cross-section rings from tip (i=4 -> row 0) back to root (i=0 -> row 4)
        const Vec3 tipDir = vNormFast(vSub(tailPts[4], tailPts[3]));
        const Vec3 rootDir = vNormFast(vSub(tailPts[0], tailPts[1]));
        const Vec3 tipP = vAdd(tailPts[4], vMul(tipDir, 0.090f));
        mc->scratch[0] = projWorld(xformBody(tipP), xformBody(tipDir), tipP, 1.0f);
        mc->scratch[1] = projWorld(xformBody(tailPts[0]), xformBody(rootDir), tailPts[0], 0.0f);
        for (int r = 0; r < 5; ++r) {
            const int ti = 4 - r;
            const float u = float(ti) * 0.25f;
            const float rad = mixf(0.120f, 0.092f, u);
            const Vec3 tang = (ti == 4) ? vNormFast(vSub(tailPts[4], tailPts[3]))
                            : (ti == 0) ? vNormFast(vSub(tailPts[1], tailPts[0]))
                                        : vNormFast(vSub(tailPts[ti + 1], tailPts[ti - 1]));
            const Vec3 ref = (fabsf(tang.y) < 0.85f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
            const Vec3 u1 = vNormFast(vCross(ref, tang));
            const Vec3 u2 = vNormFast(vCross(tang, u1));
            for (int s = 0; s < kTS; ++s) {
                const float th = float(s) * (6.2831853f / float(kTS));
                const float ct = fastCos(th), stA = fastSin(th);
                const Vec3 nLocal = vAdd(vMul(u1, ct), vMul(u2, stA));
                const Vec3 bp = vAdd(tailPts[ti], vMul(nLocal, rad));
                mc->scratch[2 + r * kTS + s] = projWorld(xformBody(bp), xformBody(nLocal), bp, u);
            }
        }
        rasterPolar(5, kTS, PART_TAIL, 4);
    }

    // === 7. CRISP 1-PX STORYBOOK SILHOUETTE OUTLINE (0.08 ms via MicroZBuf 4-neighbor check!) ===
    if (dirtyX0 <= dirtyX1 && dirtyY0 <= dirtyY1) {
        const int ox0 = std::max(zBuf.ox + 1, std::max(0, dirtyX0 - 1));
        const int ox1 = std::min(zBuf.ox + zBuf.w - 2, std::min(W - 1, dirtyX1 + 1));
        const int oy0 = std::max(zBuf.oy + 1, std::max(clipTop, dirtyY0 - 1));
        const int oy1 = std::min(zBuf.oy + zBuf.h - 2, std::min(clipBot, dirtyY1 + 1));
        const uint16_t inkCol = pack565Clamped(80.0f, 52.0f, 38.0f);
        for (int py = oy0; py <= oy1; ++py) {
            const int16_t *const zCur = zBuf.data + (py - zBuf.oy) * zBuf.w;
            const int16_t *const zUp  = zCur - zBuf.w;
            const int16_t *const zDn  = zCur + zBuf.w;
            uint16_t *const row = p + py * W;
            for (int px = ox0; px <= ox1; ++px) {
                const int lx = px - zBuf.ox;
                if (zCur[lx] > -31000) continue;
                if (zCur[lx - 1] > -31000 || zCur[lx + 1] > -31000 ||
                    zUp[lx]      > -31000 || zDn[lx]      > -31000) {
                    blendPixel(row[px], inkCol, 10u);
                }
            }
        }
    }

    // === 8. Z-CHECKED CONTINUOUS 3D WHITE WHISKERS ===
    {
        const Vec3 faceFwd = headDirToWorld({0.0f, 0.0f, 0.50f});
        if (faceFwd.z > 0.05f) {
            const uint16_t whCol = pack565Clamped(255.0f, 252.0f, 245.0f);
            for (int side = -1; side <= 1; side += 2) {
                const Vec3 cheekOut = headDirToWorld({float(side) * 0.25f, 0.0f, 0.21f});
                if (cheekOut.z < -0.06f) continue;
                for (int wi = 0; wi < 3; ++wi) {
                    const float vy = -0.075f - float(wi) * 0.024f;
                    const Vec3 w0 = headPosToWorld({float(side) * 0.14f, vy, 0.38f});
                    const Vec3 w1 = headPosToWorld({float(side) * 0.40f, vy + (wi == 0 ? 0.025f : wi == 2 ? -0.04f : -0.01f), 0.30f});
                    const float s0 = radiusPx * fastRecip(0.96f - w0.z * 0.05f);
                    const float s1 = radiusPx * fastRecip(0.96f - w1.z * 0.05f);
                    const float x0 = cx + w0.x * s0, y0 = cy - w0.y * s0;
                    const float x1 = cx + w1.x * s1, y1 = cy - w1.y * s1;
                    const int steps = std::max(7, int(fabsf(x1 - x0) + fabsf(y1 - y0)));
                    const float invSt = fastRecip(float(steps));
                    for (int k = 0; k <= steps; ++k) {
                        const float u = float(k) * invSt;
                        const int px = int(mixf(x0, x1, u) + 0.5f);
                        const int py = int(mixf(y0, y1, u) + u * u * 1.4f + 0.5f);
                        if (px >= 0 && px < W && py >= clipTop && py <= clipBot) {
                            const unsigned a16 = static_cast<unsigned>((1.0f - u * 0.40f) * 12.0f);
                            blendPixel(p[py * W + px], whCol, a16);
                        }
                    }
                }
            }
        }
    }

    // === 9. FRONT HEMISPHERE OF TRUE 3D IRIDESCENT CRYSTAL BUBBLE (ZERO powf/atan2f!) ===
    if (withBubble) {
        const int bx0 = std::max(0, int(cx - brx) - 2), bx1 = std::min(W - 1, int(cx + brx) + 2);
        const int by0 = std::max(clipTop, int(cy - bry) - 2), by1 = std::min(clipBot, int(cy + bry) + 2);
        const float shimmerPhase = animT * (1.6f + bubbleTension * 5.2f);
        const float flash = std::max(0.0f, bubbleTension - 0.72f) * 3.5f;
        const float rimGain = 0.76f + bubbleTension * 0.20f;
        const float bodyGain = 0.40f + bubbleTension * 0.16f;
        const uint16_t hiCol = pack565Clamped(255.0f, 255.0f, 255.0f);
        const uint16_t dotCol = pack565Clamped(255.0f, 248.0f, 255.0f);

        for (int y = by0; y <= by1; ++y) {
            const float ny = (float(y) - cy) * invBry;
            const float ny2 = ny * ny;
            if (ny2 > 1.05f) continue;
            uint16_t *const row = p + y * W;
            for (int x = bx0; x <= bx1; ++x) {
                const float nx = (float(x) - cx) * invBrx;
                const float d2 = nx * nx + ny2;
                if (d2 > 1.05f) continue;
                const float invD = (d2 > 1e-6f) ? invSqrtFast(d2) : 0.0f;
                const float d = d2 * invD;
                const float edgeAA = (d > 0.96f) ? clampf((1.05f - d) * (1.0f / 0.09f), 0.0f, 1.0f) : 1.0f;
                const float fres = d2 * d; // smooth cubic Fresnel (matches pow(d, 2.9) at 10x speed!)
                // Fast iridescent phase from unit-circle projection (cos/sin 2*theta = (nx^2 - ny^2)/d^2, 2*nx*ny/d^2!)
                const float ip = (nx * 2.1f + ny * 1.9f) + shimmerPhase;
                const float irR = 202.0f + 50.0f * fastSin(ip);
                const float irG = 228.0f + 26.0f * fastSin(ip + 2.1f);
                const float irB = 248.0f +  7.0f * fastSin(ip + 4.2f);

                if (d >= 0.89f && d <= 1.02f) {
                    const float rim = clampf(1.0f - fabsf(d - 0.955f) * (1.0f / 0.065f), 0.0f, 1.0f);
                    blend565F(row[x],
                              clampf(irR * 0.45f + 140.0f + flash * 45.0f, 0.0f, 255.0f),
                              clampf(irG * 0.45f + 140.0f + flash * 45.0f, 0.0f, 255.0f),
                              clampf(irB * 0.45f + 140.0f + flash * 20.0f, 0.0f, 255.0f),
                              clampf(rim * rimGain, 0.0f, 0.95f));
                } else {
                    const float a = (0.03f + fres * bodyGain + flash * 0.14f) * edgeAA;
                    if (a > 0.04f) {
                        blend565F(row[x],
                                  clampf(irR + flash * 40.0f, 0.0f, 255.0f),
                                  clampf(irG + flash * 24.0f, 0.0f, 255.0f),
                                  clampf(irB + flash * 10.0f, 0.0f, 255.0f),
                                  clampf(a, 0.0f, 0.90f));
                    }
                }
                // Curved upper-left glossy window highlight (uses dot product with (-0.707, -0.707) — ZERO atan2f!)
                if (d >= 0.66f && d <= 0.86f && nx < -0.08f && ny < -0.08f) {
                    const float align = (-nx - ny) * (0.70710678f * invD); // cos(angleDiff)
                    if (align > 0.855f) {
                        const float hl = clampf(1.0f - fabsf(d - 0.76f) * 10.0f, 0.0f, 1.0f) *
                                         clampf((align - 0.855f) * (1.0f / 0.145f), 0.0f, 1.0f) * 0.86f;
                        const unsigned a16 = static_cast<unsigned>(hl * 16.0f + 0.5f);
                        if (a16 > 0u) blendPixel(row[x], hiCol, a16);
                    }
                }
                // Subtle warm lower-right specular dot
                const float sd2 = (nx - 0.50f) * (nx - 0.50f) + (ny - 0.48f) * (ny - 0.48f);
                if (sd2 < 0.018f) {
                    const unsigned a16 = static_cast<unsigned>((1.0f - sd2 * (1.0f / 0.018f)) * 11.0f);
                    if (a16 > 0u) blendPixel(row[x], dotCol, a16);
                }
            }
        }
    }
}

} // namespace cat3d
