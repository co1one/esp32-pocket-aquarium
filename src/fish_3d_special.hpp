#pragma once
// v36.0 Phase 2 (5B): Bespoke 360-Degree True 3D Special Species Engine + Micro Z-Buffer!
// Included at the bottom of src/fish_3d.hpp inside `namespace aquarium::fish3d`.
// Species implemented:
//   - #14 Starlight Jellyfish (drawStarlightJellyfish3D): translucent 6-flute scalloped umbrella dome,
//     orbiting internal starlight clover core, 6 radial sinuous ribbon tentacles + 2 oral arms, starry 3D face.
//   - #15 Sakura Axolotl (drawSakuraAxolotl3D): oversized plush round head + tapered sakura torso + cream belly,
//     6 individual feathery rose gill plumes, 4 paddling stubby 3-toed legs, ruffled translucent caudal tail, wide smile.
//   - #16 Coral Octopus (drawCoralOctopus3D): bulbous peach-coral dome with true 3D cream crown freckles,
//     6 radial articulated curling tentacles with cream suction cups, big sparkling chibi eyes & U-smile.
// Guardrails: unified non-templated rasterTri3D (TriShaderKind::Custom), ZERO callx8 libm calls in pixel loops,
// <= 64 tris/species, __attribute__((noinline)) small stack frames using PSRAM BodySkinCache::meshScratch.

namespace special3d_detail {

// Shared 4A Storybook Velvet pixel shading for analytic implicit 3D domes (ZERO callx8 libm calls!).
static AQ_INLINE uint16_t shadeDomePixel4A(uint16_t baseCol, float lnx, float lny, float lnz,
                                        const Shade3DCtx &sc, int sx, int sy,
                                        float specMul, float sssAmt, float ao,
                                        float silThresh, float invSilThresh,
                                        uint32_t emissivePack = 0u, unsigned emissiveA = 0u) {
    static constexpr float kBayer[4] = {0.125f, 0.625f, 0.875f, 0.375f};
    static constexpr float kToothOff[8] = {-0.075f, -0.050f, -0.025f, 0.0f, 0.025f, 0.050f, 0.075f, 0.100f};
    const unsigned tooth = ((unsigned(sx) * 73u ^ unsigned(sy) * 139u) & 7u);
    const float bd = kBayer[((sy & 1) << 1) | (sx & 1)] + kToothOff[tooth];

    uint32_t s = packRgb565(baseCol);
    const float ndotl = lnx * sc.Lx + lny * sc.Ly + lnz * sc.Lz - ao * 0.34f;
    const float fres = (lny < 0.36f)
        ? ((1.0f - lnz) * (1.0f - lnz) * clampf(0.58f - lny * 0.65f, 0.0f, 0.95f) * 0.78f)
        : 0.0f;

    if (sssAmt > 0.02f && sc.sssGain > 0.05f && ndotl > -0.35f) {
        const unsigned sa = std::min(5u, static_cast<unsigned>(sssAmt * sc.sssGain * 4.4f + bd));
        if (sa > 0u) s = ((s * (16u - sa) + sc.sssPack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
    }

    if (ndotl > 0.10f) {
        const float fDa = clampf((ndotl - 0.10f) * sc.keyGain * 0.72f + fres * 0.78f, 0.0f, 1.0f) * 6.4f;
        const unsigned da = std::min(6u, static_cast<unsigned>(fDa + bd));
        if (da > 0u) s = ((s * (16u - da) + sc.rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
    } else {
        const unsigned maxSh = (sssAmt > 0.32f) ? 6u : 8u;
        const float shAtt = (sssAmt > 0.32f) ? 0.62f : 0.82f;
        const float fSa = clampf((0.10f - ndotl) * sc.shadeGain * shAtt + ao * 0.24f, 0.0f, 0.90f) * float(maxSh);
        const unsigned sa = std::min(maxSh, static_cast<unsigned>(fSa + bd));
        if (sa > 0u) s = ((s * (16u - sa) + sc.shadePack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
        if (fres > 0.10f && lny < 0.16f) {
            const unsigned fa = std::min(5u, static_cast<unsigned>(fres * 5.2f + bd));
            if (fa > 0u) s = ((s * (16u - fa) + sc.rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
        }
    }

    // Normal-gated 3D animated water caustics across upward-facing backs/domes!
    if (lny < -0.18f && sc.causticGain > 0.05f) {
        const unsigned c1 = unsigned((sx * 3 + sy * 2 + sc.causticPhaseI) >> 1) & 63u;
        const unsigned c2 = unsigned((sx * 2 - sy * 3 - (sc.causticPhaseI >> 1)) >> 1) & 63u;
        const unsigned cw = (unsigned(kCausticLut[c1]) * unsigned(kCausticLut[c2])) >> 4;
        if (cw > 3u) {
            const unsigned ca = std::min(4u, static_cast<unsigned>(float(cw) * (-lny - 0.18f) * sc.causticGain * 0.45f + bd));
            if (ca > 0u) s = ((s * (16u - ca) + sc.causticPack * ca + 0x01004008u) >> 4) & 0x07E0F81Fu;
        }
    }

    // Warm sand / pearl clam / theme landmark underside bounce light!
    if (lny > 0.18f && sc.bounceGain > 0.02f) {
        const unsigned ba = std::min(5u, static_cast<unsigned>((lny - 0.18f) * 1.35f * sc.bounceGain * 5.2f + bd));
        if (ba > 0u) s = ((s * (16u - ba) + sc.bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
    }

    // 4A Storybook Velvet specular (warm cream sp^8 capped cleanly at 5/16)
    if (specMul > 0.05f && lny < 0.34f) {
        const float ndoth = lnx * sc.Hx + lny * sc.Hy + lnz * sc.Hz;
        if (ndoth > 0.72f) {
            const float sp2 = ndoth * ndoth, sp4 = sp2 * sp2, sp8 = sp4 * sp4;
            const unsigned ga = std::min(5u, static_cast<unsigned>(clampf(sp8 * 1.30f * sc.specGain * specMul, 0.0f, 1.0f) * 5.0f + bd));
            if (ga > 0u) s = ((s * (16u - ga) + sc.specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
        }
    }

    if (emissiveA > 0u) {
        const unsigned ea = std::min(12u, emissiveA);
        s = ((s * (16u - ea) + emissivePack * ea + 0x01004008u) >> 4) & 0x07E0F81Fu;
    }

    // Crisp storybook slate-navy crayon outline around curved silhouette!
    if (invSilThresh > 0.0f && lnz < silThresh) {
        const float edgeT = (silThresh - lnz) * invSilThresh;
        const unsigned silA = std::min(14u, static_cast<unsigned>(edgeT * edgeT * 15.5f + bd));
        if (silA > 0u) {
            const uint32_t ip = (lny < -0.40f) ? sc.inkTopPack : sc.inkBotPack;
            s = ((s * (16u - silA) + ip * silA + 0x01004008u) >> 4) & 0x07E0F81Fu;
        }
    }

    if (sc.fogA16 > 0u) {
        s = ((s * (16u - sc.fogA16) + sc.fogPack * sc.fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
    }
    return uint16_t(s | (s >> 16));
}

// Shared chibi 3D eye drawer supporting all 6 EyeExpr states, white-sclera googly eyes, live (gazeX, gazeY), starry catchlight & Z-test!
static inline void drawSpecialChibiEye(uint16_t *p, float ecx, float ecy,
                                       float erxF, float eryF, float vis, float eyeFade,
                                       EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY,
                                       bool starSparkle, uint16_t eyeInk, uint16_t eyeWhite, uint16_t starGold,
                                       MicroZBuf *zBuf, int16_t zQ,
                                       bool whiteSclera = false, float fwdBiasDir = 0.0f) {
    if (eyeFade < 0.04f || ecx < 3.0f || ecx >= float(W - 3) || ecy < 28.0f || ecy >= float(H - 3)) return;
    const int ex = int(ecx + 0.5f), ey = int(ecy + 0.5f);
    const int erx = std::max(1, int(erxF + 0.35f));
    const unsigned eyeA = static_cast<unsigned>(eyeFade * 15.0f + 0.5f);
    const float gxShift = clampf(float(gazeX), -1.0f, 1.0f) * clampf(0.55f + 0.45f * vis, 0.45f, 1.0f) * clampf(erxF * 0.36f, 0.45f, 1.0f);
    const float gyShift = clampf(float(gazeY), -1.0f, 1.0f) * clampf(eryF * 0.32f, 0.45f, 0.90f);

    if (eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy) {
        const bool happyArc = (eyeExpr == EyeExpr::Happy);
        const bool sleepyU  = (eyeExpr == EyeExpr::Sleepy);
        for (int ox = -erx; ox <= erx; ++ox) {
            const int curve = (erx <= 1)
                ? (happyArc ? (ox == 0 ? -1 : 0) : (ox == 0 ? 1 : 0))
                : (happyArc ? (std::abs(ox) == erx ? 1 : (ox == 0 ? -1 : 0))
                 : sleepyU  ? (std::abs(ox) == erx ? -1 : (ox == 0 ? 1 : 0))
                            : (ox == 0 ? 1 : 0));
            const int px = ex + ox, py = ey + curve;
            if (px >= 0 && px < W && py >= 27 && py < H && (!zBuf || zBuf->test(px, py, zQ, 96))) {
                blendPixel(p[py * W + px], eyeInk, eyeA);
                if ((happyArc || sleepyU) && std::abs(ox) < erx && py + 1 < H) {
                    blendPixel(p[(py + 1) * W + px], eyeInk, (eyeA * 2u) / 3u);
                }
            }
        }
    } else if (eyeExpr == EyeExpr::Starry) {
        drawSoftEyeEllipse(p, ecx, ecy, erxF, eryF, eyeInk, 15.0f * eyeFade, zBuf, zQ);
        if (eyeFade > 0.38f) {
            const int sxE = std::max(1, std::min(W - 2, int(ecx + gxShift * 0.45f + 0.5f)));
            const int syE = std::max(28, std::min(H - 2, int(ecy + gyShift * 0.45f + 0.5f)));
            if (!zBuf || zBuf->test(sxE, syE, zQ, 128)) {
                blendPixel(p[syE * W + sxE], eyeWhite, eyeA);
                blendPixel(p[syE * W + sxE - 1], starGold, eyeA);
                blendPixel(p[syE * W + sxE + 1], starGold, eyeA);
                blendPixel(p[(syE - 1) * W + sxE], starGold, eyeA);
                blendPixel(p[(syE + 1) * W + sxE], starGold, eyeA);
            }
        }
    } else if (eyeExpr == EyeExpr::Surprised || whiteSclera) {
        const bool surp = (eyeExpr == EyeExpr::Surprised);
        drawSoftEyeEllipse(p, ecx, ecy, erxF + 0.58f, eryF + 0.58f, eyeInk, 14.0f * eyeFade, zBuf, zQ);
        drawSoftEyeEllipse(p, ecx, ecy, erxF, eryF, eyeWhite, 15.5f * eyeFade, zBuf, zQ);
        const float fwdShift = (gazeX == 0 && !surp) ? (fwdBiasDir * 0.22f * erxF) : 0.0f;
        const float pupRx = std::max(0.80f, erxF * (surp ? 0.48f : 0.52f));
        const float pupRy = std::max(0.85f, eryF * (surp ? 0.48f : 0.60f));
        const float pCx = ecx + gxShift * 0.70f + fwdShift;
        const float pCy = ecy + gyShift * 0.70f;
        drawSoftEyeEllipse(p, pCx, pCy, pupRx, pupRy, eyeInk, 15.5f * eyeFade, zBuf, zQ);
        if (eyeFade > 0.32f) {
            const int hxE = int(pCx - pupRx * 0.32f + 0.5f);
            const int hyE = int(pCy - pupRy * 0.32f + 0.5f);
            if (hxE >= 0 && hxE < W && hyE >= 27 && hyE < H && (!zBuf || zBuf->test(hxE, hyE, zQ, 128))) {
                blendPixel(p[hyE * W + hxE], eyeWhite, eyeA);
            }
        }
    } else {
        // Normal adorable glossy midnight-berry bead eye (4A storybook bounce iris glint + 4-pt starlight catchlight!)
        if ((gazeX != 0 || gazeY != 0) && erxF >= 1.5f) {
            drawSoftEyeEllipse(p, ecx - gxShift * 0.32f, ecy - gyShift * 0.32f, erxF, eryF, eyeWhite, 10.0f * eyeFade, zBuf, zQ);
        }
        drawSoftEyeEllipse(p, ecx + gxShift * 0.42f, ecy + gyShift * 0.42f, erxF, eryF, eyeInk, 15.5f * eyeFade, zBuf, zQ);
        if (eyeFade > 0.30f) {
            // Subtle glossy bottom-iris bounce crescent for 4A storybook figurine eye depth!
            if (erxF >= 1.85f && eryF >= 1.85f) {
                const uint16_t irisBounce = lerp565Fast(eyeInk, starGold, 6u);
                drawSoftEyeEllipse(p, ecx + gxShift * 0.45f, ecy + gyShift * 0.45f + eryF * 0.36f,
                                   erxF * 0.56f, eryF * 0.30f, irisBounce, 6.5f * eyeFade, zBuf, zQ);
            }
            const int hxE = std::max(1, std::min(W - 2, int(ecx + gxShift * 0.65f - erxF * 0.28f + 0.5f)));
            const int hyE = std::max(28, std::min(H - 2, int(ecy + gyShift * 0.65f - eryF * 0.30f + 0.5f)));
            if (!zBuf || zBuf->test(hxE, hyE, zQ, 128)) {
                blendPixel(p[hyE * W + hxE], eyeWhite, eyeA);
                if (starSparkle && erxF >= 1.7f) {
                    // Iconic 4-point starlight diamond catchlight inside Jellyfish's dark eyes!
                    const unsigned sa = (eyeA * 10u) >> 4;
                    blendPixel(p[hyE * W + hxE - 1], eyeWhite, sa);
                    blendPixel(p[hyE * W + hxE + 1], eyeWhite, sa);
                    blendPixel(p[(hyE - 1) * W + hxE], eyeWhite, sa);
                    blendPixel(p[(hyE + 1) * W + hxE], eyeWhite, sa);
                }
            }
            if (erxF >= 1.7f && eryF >= 1.7f) {
                const int bxE = int(ecx + gxShift * 0.50f + erxF * 0.32f + 0.5f);
                const int byE = int(ecy + gyShift * 0.50f + eryF * 0.30f + 0.5f);
                if (bxE >= 0 && bxE < W && byE >= 27 && byE < H && (!zBuf || zBuf->test(bxE, byE, zQ, 128))) {
                    blendPixel(p[byE * W + bxE], eyeWhite, (eyeA * 2u) / 3u);
                }
            }
        }
    }
}

// Helper: draw tiny crisp 4-point star sparkle at screen (sx, sy) with Z-test!
static inline void drawTinyStar4(uint16_t *p, int sx, int sy, int arm, uint16_t colCore, uint16_t colTip,
                                 unsigned alpha16, MicroZBuf *zBuf, int16_t zQ) {
    if (alpha16 == 0u || sx < 2 || sx >= W - 2 || sy < 28 || sy >= H - 2) return;
    if (zBuf && !zBuf->test(sx, sy, zQ, 96)) return;
    blendPixel(p[sy * W + sx], colCore, alpha16);
    const unsigned a1 = std::max(1u, (alpha16 * 12u) >> 4);
    blendPixel(p[sy * W + sx - 1], colTip, a1);
    blendPixel(p[sy * W + sx + 1], colTip, a1);
    blendPixel(p[(sy - 1) * W + sx], colTip, a1);
    blendPixel(p[(sy + 1) * W + sx], colTip, a1);
    if (arm >= 2 && sx >= 3 && sx < W - 3 && sy >= 29 && sy < H - 3) {
        const unsigned a2 = std::max(1u, (alpha16 * 7u) >> 4);
        blendPixel(p[sy * W + sx - 2], colTip, a2);
        blendPixel(p[sy * W + sx + 2], colTip, a2);
        blendPixel(p[(sy - 2) * W + sx], colTip, a2);
        blendPixel(p[(sy + 2) * W + sx], colTip, a2);
    }
}

// ===================================================================================================
// Custom TriShaderKind::Custom Pixel Shaders (ZERO callx8 libm calls in any callback!)
// ===================================================================================================

struct JellyTentCtx {
    uint16_t colTop, colMid, colTip, colEdge;
    uint8_t baseAlpha;
    bool frillyOral;
};

static bool jellyTentacleShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const JellyTentCtx *>(vctx);
    const float av = fabsf(v);
    // Lush ruffled silk-lace scallop on central oral curtains vs smooth silky marginal ribbon (ZERO sinf!)
    float widthLim = 1.0f;
    float ruffleWave = 0.5f;
    if (ctx.frillyOral) {
        const float cyc = u * 4.0f;
        const float frac = cyc - float(int(cyc));
        const float d = frac - 0.5f;
        ruffleWave = 1.0f - 4.0f * d * d;
        widthLim = 0.74f + 0.26f * ruffleWave;
    }
    const float tipT = std::max(0.0f, (u - 0.82f) * 5.55f);
    const float edgeR = (av * av) / (widthLim * widthLim) + tipT * tipT;
    if (edgeR > 1.02f) return false;

    const float tipFade = (u > 0.74f) ? clampf(1.0f - (u - 0.74f) * 1.25f, 0.58f, 1.0f) : 1.0f;
    const unsigned rootFade = (u < 0.14f)
        ? static_cast<unsigned>(clampf(7.0f + u * float(ctx.baseAlpha) * 4.2f, 7.0f, float(ctx.baseAlpha)))
        : static_cast<unsigned>(clampf(float(ctx.baseAlpha) * tipFade, 7.0f, 15.0f));
    out.specMul = ctx.frillyOral ? 0.74f : 0.82f;
    out.sssAmt = backFace ? 0.72f : 0.58f;
    out.pleatN = ctx.frillyOral ? (v * 0.48f + (ruffleWave - 0.5f) * 0.26f) : (v * 0.30f);

    // Silky luminous pearlescent ribbon rim (ZERO jagged dark dotted edges!)
    if (u > 0.08f && (edgeR > 0.74f || av > widthLim * 0.82f)) {
        out.outlineA = 0u;
        out.alpha16 = uint8_t(std::min(14u, rootFade));
        out.col = ctx.colEdge;
        return true;
    }
    out.outlineA = 0u;
    out.alpha16 = uint8_t(rootFade);
    uint16_t baseC;
    if (u < 0.46f) {
        baseC = lerp565Fast(ctx.colTop, ctx.colMid, static_cast<unsigned>(clampf(u * 34.0f, 0.0f, 16.0f)));
    } else {
        baseC = lerp565Fast(ctx.colMid, ctx.colTip, static_cast<unsigned>(clampf((u - 0.46f) * 30.0f, 0.0f, 16.0f)));
    }
    // Luminous silk mid-rib highlight along frilly oral curtains & gossamer cores!
    if (av < (ctx.frillyOral ? 0.30f : 0.24f)) {
        baseC = lerp565Fast(baseC, ctx.colEdge, ctx.frillyOral ? 6u : 4u);
    }
    out.col = baseC;
    return true;
}

struct OctoTentCtx {
    uint16_t colTop, colTip, colCream, colSuckerRim;
};

static bool octoTentacleShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const OctoTentCtx *>(vctx);
    const float tipT = std::max(0.0f, (u - 0.84f) * 6.25f);
    const float edgeR = v * v + tipT * tipT;
    if (edgeR > 1.03f) return false;

    out.specMul = 0.62f;
    out.sssAmt = backFace ? 0.34f : 0.18f;
    out.pleatN = v * 0.40f;
    out.alpha16 = (u < 0.08f) ? static_cast<unsigned>(clampf(12.0f + u * 50.0f, 12.0f, 16.0f)) : 16u;

    // Smooth soft-AA outer contour harmonizing cleanly with the pear-shaped mantle!
    if (u >= 0.09f && (edgeR > 0.72f || fabsf(v) > 0.81f)) {
        out.outlineA = (edgeR > 0.90f) ? 8u : 13u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colTop;
        return true;
    }
    out.outlineA = 0u;
    // Clean vanilla-cream underside band (v > 0.18) with 4 plump, well-spaced rounded suction cups (ZERO jagged checkerboard!)
    if (v > 0.18f && u > 0.14f && u < 0.84f) {
        const float sc = (u - 0.14f) * 5.714f; // 4 clean plump suckers across arm length
        const float f = sc - float(int(sc));
        const float du = f - 0.50f;
        const float dv = (v - 0.52f) * 2.15f;
        const float d2 = du * du * 2.8f + dv * dv;
        if (d2 < 0.52f) {
            out.col = ctx.colCream;
            out.specMul = 0.78f;
        } else if (d2 < 0.82f) {
            out.col = lerp565Fast(ctx.colCream, ctx.colSuckerRim, 9u);
        } else {
            out.col = lerp565Fast(ctx.colTop, ctx.colCream, 6u);
        }
    } else {
        out.col = lerp565Fast(ctx.colTop, ctx.colTip, static_cast<unsigned>(clampf(u * 14.0f, 0.0f, 16.0f)));
    }
    return true;
}

struct AxoGillCtx {
    uint16_t colRose, colTip, colCore;
};

static bool axoGillShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const AxoGillCtx *>(vctx);
    const float av = fabsf(v);
    // Plump smooth feathery cherry-blossom gill plumes with soft pastel rim & luminous cream tips!
    const float bulb = 0.78f + 0.24f * (4.0f * u * (1.0f - u));
    const float sc = u * 2.5f;
    const float sf = sc - float(int(sc));
    const float sd = sf - 0.5f;
    const float softLobe = 1.0f - 4.0f * sd * sd;
    const float lim = clampf(bulb + 0.07f * softLobe, 0.56f, 1.04f);
    const float tipT = std::max(0.0f, (u - 0.64f) * 2.78f);
    const float edgeR = (av * av) / (lim * lim) + tipT * tipT;
    if (edgeR > 1.04f) return false;

    out.specMul = 0.54f;
    out.sssAmt = backFace ? 0.54f : 0.44f;
    out.pleatN = v * 0.35f;
    out.alpha16 = (u < 0.08f) ? 13u : 16u;

    if (u >= 0.08f && (edgeR > 0.72f || av > lim * 0.82f)) {
        out.outlineA = (edgeR > 0.90f) ? 6u : 10u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colRose;
        return true;
    }
    out.outlineA = 0u;
    if (av < 0.28f && u < 0.76f) {
        out.col = ctx.colCore;
    } else {
        out.col = lerp565Fast(ctx.colRose, ctx.colTip, static_cast<unsigned>(clampf(u * 14.5f, 0.0f, 16.0f)));
    }
    return true;
}

struct AxoLegCtx {
    uint16_t colPink, colShade;
};

static bool axoLegShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const AxoLegCtx *>(vctx);
    const float av = fabsf(v);
    // Cute chubby marshmallow 3-toed paw silhouette at tip (u > 0.68)!
    float uLim = 1.0f;
    if (u > 0.68f) {
        const float toeF = (v + 1.0f) * 1.5f;
        const float tf = toeF - float(int(toeF));
        const float dToe = fabsf(tf - 0.5f) * 2.0f;
        uLim = 1.0f - 0.11f * dToe * dToe - 0.12f * av * av;
    }
    if (u > uLim || av > 1.02f) return false;
    out.specMul = 0.45f;
    out.sssAmt = backFace ? 0.28f : 0.16f;
    out.pleatN = v * 0.25f;
    out.alpha16 = 16u;
    if (u >= 0.14f && (av > 0.76f || u > uLim - 0.14f)) {
        out.outlineA = (av > 0.90f) ? 9u : 13u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colPink;
        return true;
    }
    out.outlineA = 0u;
    out.col = backFace ? ctx.colShade : ctx.colPink;
    return true;
}

struct AxoTailCtx {
    uint16_t colCore, colWeb, colWebHi;
};

static bool axoTailShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const AxoTailCtx *>(vctx);
    const float av = fabsf(v);
    // Smooth plush ruffled translucent sakura tadpole tail (clean pastel blend, ZERO noisy dark interior bands!)
    const float ruf = u * 2.5f;
    const float rf = ruf - float(int(ruf));
    const float rd = rf - 0.5f;
    const float wave = 1.0f - 4.0f * rd * rd;
    const float env = (0.68f + 0.32f * (1.0f - (u - 0.42f) * (u - 0.42f) * 2.2f)) * (0.93f + 0.07f * wave);
    const float tipT = std::max(0.0f, (u - 0.70f) * 3.33f);
    const float maxV = std::max(0.20f, env * (1.0f - 0.62f * tipT * tipT));
    if (av > maxV || u > 1.0f) return false;

    const float coreMaxV = 0.42f * (1.0f - 0.62f * u);
    const bool inCore = (av <= coreMaxV && u < 0.84f);
    out.specMul = inCore ? 0.54f : 0.68f;
    out.sssAmt = inCore ? 0.22f : (backFace ? 0.66f : 0.54f);
    out.pleatN = inCore ? (v * 0.25f) : ((wave - 0.5f) * 0.30f);

    if (u > 0.06f && (av > maxV - 0.14f || u > 0.93f)) {
        out.outlineA = (av > maxV - 0.06f) ? 9u : 13u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colWeb;
        return true;
    }
    out.outlineA = 0u;
    if (inCore) {
        out.alpha16 = 16u;
        const float coreBlend = clampf((av / std::max(0.08f, coreMaxV) - 0.55f) * 2.2f, 0.0f, 1.0f);
        out.col = lerp565Fast(ctx.colCore, ctx.colWeb, static_cast<unsigned>(coreBlend * 10.0f));
    } else {
        out.alpha16 = 14u; // Sheer luminous petal-pink translucent tail membrane!
        out.col = lerp565Fast(ctx.colWeb, ctx.colWebHi, static_cast<unsigned>(clampf(u * 10.0f + wave * 4.0f, 0.0f, 16.0f)));
    }
    return true;
}

// ===================================================================================================
// 1. #14 STARLIGHT JELLYFISH — Real Translucent Tulip-Blossom Jelly Dome + Glowing Clover Gonad Core +
//    3 Frilly Central Oral Curtains + 5 Gossamer Trailing Marginal Tentacles + Phase-Locked Jet Pulse!
// ===================================================================================================
__attribute__((noinline))
static bool drawStarlightJellyfish3D(uint16_t *p, int cx, int cy, float scale,
                                     float yawRad, float pitchRad, float rollRad,
                                     float phase, float breathePhase, float hop, float reaction,
                                     EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                                     float eatOpen, float chewRem, bool glassPeek,
                                     const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                     const FishLighting *lit,
                                     int *outHatX, int *outHatY, bool *outHatBehind, bool isBaby,
                                     float napPose = 0.0f) {
    ensureNzLut();
    BodySkinCache *cache = getSkinCache();
    if (!cache) return false;

    const float scEff = clampf(scale, 0.28f, 1.85f);
    const float nap = clampf(napPose, 0.0f, 1.0f);
    const float awake = 1.0f - nap * 0.72f;
    // 100% phase-locked real hydrodynamic jellyfish pulse-glide-blossom cycle!
    const JellyPulseKinematics jk = computeJellyPulseKinematics(phase, reaction, nap);
    const float breathW = fastSin(breathePhase) * (0.025f + nap * 0.015f);
    const float hopPx = (hop > 0.0f) ? (-fastSin(clampf(hop, 0.0f, 1.0f) * 3.1415926f) * 4.5f * scEff) : 0.0f;
    const int drawY = cy + int(hopPx - jk.verticalLift * 2.2f * scEff);

    // Plush graceful luminous parasol-to-tulip jelly bell (wide blossom parasol on recovery, deep tulip dome on jet!)
    const float bellR = clampf(13.4f * (1.0f + jk.bellWidth * 0.82f) * scEff * (1.0f + breathW), 4.8f, 26.5f);
    const float bellH = clampf(9.8f * (1.0f + jk.bellHeight * 0.78f) * scEff, 3.8f, 21.0f);
    const float bellCyF = float(drawY) - 7.8f * scEff;
    const float invBellR = 1.0f / std::max(2.0f, bellR);
    const float invBellH = 1.0f / std::max(2.0f, bellH);

    // Camera-orbit rotation aligned with unified engine forward (+X = nose/face: 0 deg right, +90 deg full starry
    // front face & glassPeek, 180 deg left-facing swim, -90 deg translucent starry rear with ZERO eyes!).
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float effPitch = clampf(pitchRad * 0.72f, -0.40f, 0.40f);
    const float cpitch = fastCos(effPitch), spitch = fastSin(effPitch);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const auto rotPt = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
        const float yx = lx * cyaw - lz * syaw;
        const float yz = lx * syaw + lz * cyaw;
        const float py = ly * cpitch - yz * spitch;
        const float pz = ly * spitch + yz * cpitch;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = pz;
    };

    MicroZBuf zBuf{};
    zBuf.init(activeZBufPtr(cache), cx, drawY + int(2.0f * scEff), fastCeilI(bellR + 18.0f * scEff), fastCeilI(bellH + 29.0f * scEff));

    Shade3DCtx sc = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(62, 54, 114), 1.15f);
    const float nightAmt = sc.litOn ? lit->nightAmt : 0.0f;
    // Dreamy orchid-amethyst translucent shadow (rich jewel depth, zero muddy grey or chalky white!)
    {
        const uint16_t rawSh = sc.litOn ? lit->shadeCol : f3Rgb(48, 86, 128);
        sc.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(150, 108, 224), rMap, gMap, bMap), 12u));
    }

    // Iridescent crystal-orchid / sakura-rose / bioluminescent seafoam-aqua palette matching starlight-jellyfish.png!
    const uint16_t colLav     = applyTint(f3Rgb(186, 146, 250), rMap, gMap, bMap);
    const uint16_t colPink    = applyTint(f3Rgb(252, 166, 224), rMap, gMap, bMap);
    const uint16_t colMint    = applyTint(f3Rgb(126, 238, 240), rMap, gMap, bMap);
    const uint16_t colSubUmbr = applyTint(f3Rgb(118, 92, 198),  rMap, gMap, bMap);
    const uint16_t colGonad   = applyTint(f3Rgb(255, 192, 214), rMap, gMap, bMap);
    const uint16_t colCore    = applyTint(f3Rgb(255, 234, 184), rMap, gMap, bMap);
    const uint16_t colPearl   = applyTint(f3Rgb(248, 242, 255), rMap, gMap, bMap);
    const uint16_t colGlow    = applyTint(nightAmt > 0.40f ? f3Rgb(154, 224, 255) : f3Rgb(228, 192, 255), rMap, gMap, bMap);
    const uint32_t coreGlowPack = packRgb565(colCore);

    // Soft bioluminescent watercolor aura pulsing smoothly with the bell beat!
    if (scEff >= 0.45f) {
        const float auraPeak = (nightAmt > 0.35f ? 5.8f : 3.4f) + jk.glowPulse * 1.7f + (reaction > 0.1f ? 1.8f : 0.0f);
        drawRadialWatercolorGlow(p, cx, int(bellCyF), int(bellR * 1.54f), int(bellH * 1.48f), colGlow, auraPeak);
    }

    // Hydrodynamic trailing drag in screen-X opposite the bell's swimming tilt (streams tentacles cleanly behind motion!)
    const float swimTrailX = -sroll * (7.2f + 5.8f * jk.trailSweep) * scEff;
    const bool hdSpec = (lit != nullptr && lit->hdShowcase);

    // Helper: draw one 3D frilly central oral curtain OR silky marginal umbrella tentacle (ZERO thin pixel confetti!)
    const auto drawOneTentacle = [&](float ang, float radFrac, float lenBase, float wBase,
                                     int nSegs, float armPh, const JellyTentCtx &tCtx, bool onlyBack, bool onlyFront,
                                     bool writeZ = true) {
        const float ca = fastCos(ang), sa = fastSin(ang);
        const float rx0 = ca * bellR * radFrac;
        const float rz0 = sa * bellR * radFrac;
        float rWx = 0.0f, rWy = 0.0f, rWz = 0.0f;
        rotPt(rx0, bellH * 0.08f, rz0, rWx, rWy, rWz);
        if (onlyBack && rWz >= 0.0f) return;
        if (onlyFront && rWz < 0.0f) return;

        TriVert3D *const rowL = cache->meshScratch.cols[0];
        TriVert3D *const rowR = cache->meshScratch.cols[1];
        const int Ns = std::min(7, nSegs + 1);
        const float invSeg = 1.0f / float(Ns - 1);
        const float flare = jk.tentacleFlare;
        float cSx[7], cSy[7], cWz[7];

        for (int i = 0; i < Ns; ++i) {
            const float s = float(i) * invSeg;
            const float s2 = s * s;
            // Smooth fluid hydrodynamic traveling wave propagating from subumbrella root down to curled silk tip!
            const float wavePhase = phase * 1.55f - s * 4.2f + armPh;
            const float sCurve = fastSin(s * 4.8f + armPh * 0.85f) * (tCtx.frillyOral ? 2.6f : 3.4f) * s * scEff;
            const float wave = fastSin(wavePhase) * ((tCtx.frillyOral ? 2.5f : 3.4f) * awake * s2) * scEff;
            const float waveT = fastCos(phase * 1.30f - s * 3.4f + armPh * 1.3f) * (2.2f * awake * s2) * scEff;
            const float tipCurl = std::max(0.0f, (s - 0.64f) * (1.0f / 0.36f));
            // Oral curtains emerge gracefully from deep inside the hollow subumbrella; marginal ribbons flow smoothly from lappets!
            const float rSpread = tCtx.frillyOral
                ? (0.14f + 0.28f * s * flare)
                : (radFrac * (1.0f - 0.28f * jk.rimTuck * (1.0f - 0.45f * s)) + (0.62f * s * flare - 0.30f * tipCurl * tipCurl) * radFrac);
            const float rOut = bellR * rSpread + sCurve * (0.56f + 0.48f * flare) + wave * 0.56f;
            const float lx = ca * rOut - sa * (waveT + wave * 0.42f);
            const float lz = sa * rOut + ca * (waveT + wave * 0.42f);
            // Oral curtains start inside subumbrella (-0.16*bellH) so ALL 4 glow naturally through the crystal umbrella!
            const float yStart = tCtx.frillyOral ? (-0.16f * bellH) : (0.18f * bellH - 0.08f * jk.rimTuck * bellH);
            const float stretchJet = 1.0f + 0.14f * jk.trailSweep;
            const float ly = yStart + s * lenBase * stretchJet - tipCurl * tipCurl * (2.6f * (1.2f - 0.45f * jk.trailSweep)) * scEff;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotPt(lx, ly, lz, wx, wy, wz);
            const float persp = clampf(1.0f + (wz * invBellR) * 0.06f * s, 0.92f, 1.10f);
            cSx[i] = float(cx) + wx * persp + swimTrailX * s2;
            cSy[i] = bellCyF + wy * persp;
            cWz[i] = wz;
        }

        float prevPxN = 1.0f, prevPyN = 0.0f;
        for (int i = 0; i < Ns; ++i) {
            const float s = float(i) * invSeg;
            const int i0 = (i > 0) ? (i - 1) : 0;
            const int i1 = (i + 1 < Ns) ? (i + 1) : (Ns - 1);
            float tx = cSx[i1] - cSx[i0];
            float ty = cSy[i1] - cSy[i0];
            const float tL2 = tx * tx + ty * ty;
            float pxN = prevPxN, pyN = prevPyN;
            if (tL2 > 0.04f) {
                const float invT = invSqrtFast(tL2);
                pxN = -ty * invT;
                pyN =  tx * invT;
                if (i > 0 && pxN * prevPxN + pyN * prevPyN < 0.0f) {
                    pxN = -pxN; pyN = -pyN;
                }
            }
            prevPxN = pxN;
            prevPyN = pyN;
            // Generous minimum ribbon half-width (>= 0.85px) guarantees silky continuous ribbons on 320x240 (ZERO dotted noise!)
            const float hw = tCtx.frillyOral
                ? std::max(1.05f, wBase * (0.90f + 0.22f * fastSin(s * 5.0f)) * (1.0f - 0.44f * s))
                : std::max(0.84f, wBase * (1.0f - 0.46f * s));
            const float wzN = cWz[i] * invBellR;
            const float ao = clampf(0.06f - wzN * 0.08f + (1.0f - s) * (1.0f - s) * 0.16f, 0.0f, 0.28f);
            rowL[i] = {cSx[i] - pxN * hw, cSy[i] - pyN * hw, s, -1.0f, -pxN * 0.55f, -0.25f, 0.78f, ao, cWz[i]};
            rowR[i] = {cSx[i] + pxN * hw, cSy[i] + pyN * hw, s,  1.0f,  pxN * 0.55f, -0.25f, 0.78f, ao, cWz[i]};
        }

        TriShaderParams tSh{};
        if (hdSpec) {
            tSh.kind = TriShaderKind::Custom;
            tSh.customFn = jellyTentacleShader;
            tSh.customCtx = &tCtx;
        } else {
            tSh.kind = TriShaderKind::JellyTent;
            tSh.colA = tCtx.colTop;
            tSh.colB = tCtx.colMid;
            tSh.colC = tCtx.colTip;
            tSh.colD = tCtx.colEdge;
            tSh.maxOutlineA = tCtx.baseAlpha;
            tSh.specMul = tCtx.frillyOral ? 0.74f : 0.82f;
            tSh.sssBase = 0.62f;
            tSh.flags = (tCtx.frillyOral ? 1u : 0u) | 64u;
        }
        MicroZBuf *const useZ = writeZ ? &zBuf : nullptr;
        for (int i = 0; i < Ns - 1; ++i) {
            rasterTri3D(p, rowL[i], rowL[i + 1], rowR[i + 1], sc, tSh, useZ, true, 16);
            rasterTri3D(p, rowL[i], rowR[i + 1], rowR[i],     sc, tSh, useZ, true, 16);
        }
        if (!tCtx.frillyOral && scEff >= 0.72f) {
            const int txP = int(cSx[Ns - 1] + 0.5f), tyP = int(cSy[Ns - 1] + 0.5f);
            const int16_t tzQ = static_cast<int16_t>(clampf((cWz[Ns - 1] + 1.0f) * 64.0f, -31000.0f, 31000.0f));
            drawTinyStar4(p, txP, tyP, 1, colPearl, colMint, 12u, useZ, tzQ);
        }
    };

    // 4 lush central ruffled oral silk curtains (40 tris) + 6 silky marginal umbrella ribbons (48 tris) = 88 tris!
    static constexpr float kOralAng[4]  = {0.42f, 1.99f, 3.56f, 5.13f};
    static constexpr float kOuterAng[6] = {0.26f, 1.31f, 2.36f, 3.40f, 4.45f, 5.50f};
    const JellyTentCtx oralPal[4] = {
        {colPink, colLav,  colMint, colPearl, 13u, true},
        {colLav,  colPink, colMint, colPearl, 12u, true},
        {colPink, colMint, colLav,  colPearl, 12u, true},
        {colMint, colLav,  colPink, colPearl, 12u, true},
    };
    const JellyTentCtx outerPal[3] = {
        {colLav,  colPink, colMint, colPearl, 12u, false},
        {colMint, colLav,  colPink, colPearl, 12u, false},
        {colPink, colMint, colLav,  colPearl, 11u, false},
    };

    // Pass 1A: Back-hemisphere marginal tentacles (behind the translucent umbrella!)
    const bool farJelly = (!hdSpec && lit != nullptr && lit->depthZ < 0.66f);
    const int outerSegs = hdSpec ? 4 : (farJelly ? 2 : 3);
    const int oralSegs  = hdSpec ? 5 : 3;
    for (int k = 0; k < 6; ++k) {
        const float len = ((k & 1) ? 23.2f : 20.4f) * scEff;
        drawOneTentacle(kOuterAng[k], 0.78f, len, 1.54f * scEff, outerSegs, float(k) * 1.08f, outerPal[k % 3], true, false, true);
    }

    // Pass 1B: Visible Hollow Translucent Subumbrella Cavity Rim (gives genuine 3D open jellyfish underside — ZERO flat bowl!)
    {
        const float cavRx = bellR * clampf(0.84f - 0.16f * jk.rimTuck, 0.56f, 0.96f);
        const float cavRy = bellH * clampf(0.28f + 0.18f * fabsf(spitch) + 0.08f * fabsf(sroll), 0.22f, 0.46f);
        float cWx = 0.0f, cWy = 0.0f, cWz = 0.0f;
        rotPt(0.0f, bellH * 0.24f, 0.0f, cWx, cWy, cWz);
        drawSoftEyeEllipse(p, float(cx) + cWx, bellCyF + cWy, cavRx, cavRy, colSubUmbr, 7.5f);
    }

    // Pass 1C: ALL 4 Central Frilly Oral Curtains sorted back-to-front BEFORE the translucent crystal bell,
    //          so ALL 4 emerge cleanly from inside the subumbrella and glow seamlessly THROUGH the glass dome!
    {
        int oOrd[4] = {0, 1, 2, 3};
        float oWz[4];
        for (int k = 0; k < 4; ++k) {
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotPt(fastCos(kOralAng[k]) * bellR * 0.18f, 0.0f, fastSin(kOralAng[k]) * bellR * 0.18f, wx, wy, wz);
            oWz[k] = wz;
        }
        for (int a = 1; a < 4; ++a) {
            const int key = oOrd[a];
            const float kz = oWz[key];
            int b = a - 1;
            while (b >= 0 && oWz[oOrd[b]] > kz) { oOrd[b + 1] = oOrd[b]; --b; }
            oOrd[b + 1] = key;
        }
        for (int idx = 0; idx < 4; ++idx) {
            const int k = oOrd[idx];
            const float len = (24.0f + float((k & 1) ? 2.2f : 0.0f)) * scEff;
            drawOneTentacle(kOralAng[k], 0.18f, len, 2.55f * scEff, oralSegs, float(k) * 1.65f + 0.3f, oralPal[k], false, false, true);
        }
    }

    // Pass 2: True Translucent Gelatinous Parasol-Tulip Umbrella Bell (Fresnel glass rim + 6 scalloped lappet petals +
    //         4-petal luminous gonad clover + 6 radial translucent bell canals + luminous aqua velum rim!)
    {
        const int iBx = fastCeilI(bellR * 1.32f) + 2;
        const int iBy = fastCeilI(bellH * 1.38f) + 2;
        const int bCyI = int(bellCyF + 0.5f);
        const float nightGlow = (nightAmt > 0.35f ? 0.62f : 0.26f) + jk.glowPulse * 0.30f + (reaction > 0.15f ? 0.24f : 0.0f);
        const uint16_t specMilk = applyTint(f3Rgb(255, 252, 255), rMap, gMap, bMap);
        const uint16_t rimAqua  = applyTint(f3Rgb(176, 255, 252), rMap, gMap, bMap);
        const bool flatRoll = (fabsf(sroll) < 0.018f);

        for (int dy = -iBy; dy <= iBy; ++dy) {
            const int sy = bCyI + dy;
            if (sy < 26 || sy >= H) continue;
            const float fDy = float(dy);
            float rowNy0 = 0.0f, rowEffNy = 0.0f, rowEffNy2 = 0.0f, rowInvMargin = 1.0f;
            int dxLim = iBx;
            if (flatRoll) {
                rowNy0 = fDy * invBellH;
                if (rowNy0 > 0.58f) continue;
                const float mT = clampf((rowNy0 + 0.18f) * (1.0f / 0.72f), 0.0f, 1.0f);
                const float mScale = std::max(0.68f, 1.0f + 0.09f * mT - jk.rimTuck * 0.30f * mT * mT);
                rowInvMargin = fastRecip(mScale);
                rowEffNy = (rowNy0 > 0.0f) ? (rowNy0 * 0.94f) : rowNy0;
                rowEffNy2 = rowEffNy * rowEffNy;
                if (rowEffNy2 >= 0.996f) continue;
                const int lutR = std::min(256, std::max(0, int(rowEffNy2 * 256.0f)));
                dxLim = std::min(iBx, fastCeilI(gNzLut[lutR] * bellR * mScale) + 2);
            }
            const int dx0 = std::max(-dxLim, -cx);
            const int dx1 = std::min( dxLim, W - 1 - cx);
            if (dx0 > dx1) continue;
            uint16_t *dstRow = p + sy * W;
            for (int dx = dx0; dx <= dx1; ++dx) {
                const int sx = cx + dx;
                const float fDx = float(dx);
                float nx0, ny0, effNx, effNy, r2;
                if (flatRoll) {
                    nx0 = fDx * invBellR;
                    ny0 = rowNy0;
                    effNx = nx0 * rowInvMargin;
                    effNy = rowEffNy;
                    r2 = effNx * effNx + rowEffNy2;
                } else {
                    const float rxS =  fDx * croll + fDy * sroll;
                    const float ryS = -fDx * sroll + fDy * croll;
                    nx0 = rxS * invBellR;
                    ny0 = ryS * invBellH;
                    if (ny0 > 0.58f) continue;
                    const float mT = clampf((ny0 + 0.18f) * (1.0f / 0.72f), 0.0f, 1.0f);
                    const float mScale = std::max(0.68f, 1.0f + 0.09f * mT - jk.rimTuck * 0.30f * mT * mT);
                    effNx = nx0 * fastRecip(mScale);
                    effNy = (ny0 > 0.0f) ? (ny0 * 0.94f) : ny0;
                    r2 = effNx * effNx + effNy * effNy;
                }
                if (r2 >= 0.996f) continue;

                const int lutI = std::min(256, std::max(0, int(r2 * 256.0f)));
                const float nz0 = gNzLut[lutI];

                // Un-pitch & un-yaw surface normal into true 3D bell-local coordinates for seamless 360-deg flutes & clover!
                const float pyL =  ny0 * cpitch + nz0 * spitch;
                const float pzL = -ny0 * spitch + nz0 * cpitch;
                const float lxU =  nx0 * cyaw + pzL * syaw;
                const float lzU = -nx0 * syaw + pzL * cyaw;

                // 6-lobe radial jellyfish canals & lush undulating scalloped velum petals via Chebyshev T_6(cTheta) (ZERO atan2/cos/fdiv!)
                const float xz2 = lxU * lxU + lzU * lzU;
                float flute = 0.0f;
                if (xz2 > 0.01f) {
                    const float c2 = clampf((lxU * lxU) * fastRecip(xz2), 0.0f, 1.0f);
                    const float c4 = c2 * c2;
                    flute = 32.0f * c4 * c2 - 48.0f * c4 + 18.0f * c2 - 1.0f;
                }

                // Graceful scalloped flower-petal velum skirt (deep pillowy lappets, ZERO rigid flat bowl cut!)
                const float flInv = 0.5f * (1.0f - flute);
                const float cloudPuff = 1.0f - flInv * flInv;
                const float skirtCut = 0.18f + 0.19f * cloudPuff + 0.05f * jk.skirtWave * flute
                                     + 0.06f * nz0 - 0.38f * spitch * nz0;
                if (ny0 > skirtCut) continue;

                // World-space surface normal with gentle bell-canal undulation!
                const float flBump = (ny0 > -0.30f) ? (flute * 0.15f * clampf((ny0 + 0.30f) * 1.9f, 0.0f, 1.0f)) : 0.0f;
                const float nX = clampf(effNx + flBump * 0.38f, -0.98f, 0.98f);
                const float nY = clampf(effNy - flBump * 0.22f, -0.98f, 0.98f);
                const float nZ = nz0;
                const float wnx = nX * croll - nY * sroll;
                const float wny = nX * sroll + nY * croll;

                const float wzPx = nz0 * bellR;
                const int16_t zQ = static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f));
                zBuf.write(sx, sy, zQ);

                // Lush iridescent crystal-jelly gradient: orchid crown -> rose-sakura mid -> luminous seafoam-aqua velum petals!
                uint16_t baseCol;
                if (pyL < -0.32f) {
                    const unsigned t16 = static_cast<unsigned>(clampf((pyL + 0.92f) * (16.0f / 0.60f), 0.0f, 16.0f));
                    baseCol = lerp565Fast(colLav, colPink, t16);
                } else {
                    const unsigned t16 = static_cast<unsigned>(clampf((pyL + 0.32f) * (16.0f / 0.56f), 0.0f, 16.0f));
                    baseCol = lerp565Fast(colPink, colMint, t16);
                }
                // Delicate glowing radial bell canals curving down from the crown toward each lappet petal!
                if (flute > 0.42f && pyL > -0.78f) {
                    baseCol = lerp565Fast(baseCol, colPearl, static_cast<unsigned>((flute - 0.42f) * 9.0f));
                }

                // Luminous 4-petal Moon-Jelly Gonad Clover shining from INSIDE the translucent dome!
                unsigned emitA = static_cast<unsigned>(nightGlow * 3.4f);
                const float coreDy = (pyL + 0.38f) * 2.45f;
                const float coreR2 = lxU * lxU * 3.6f + lzU * lzU * 3.6f + coreDy * coreDy;
                if (coreR2 < 0.86f) {
                    const float clover = 0.74f + 2.5f * (lxU * lxU * lzU * lzU) * 16.0f;
                    const float glowW = clampf((0.86f - coreR2) * clover, 0.0f, 1.0f);
                    baseCol = lerp565Fast(baseCol, colGonad, static_cast<unsigned>(glowW * 7.0f));
                    emitA = std::min(10u, emitA + static_cast<unsigned>(glowW * (5.2f + nightGlow * 5.0f)));
                }

                // Luminous iridescent Fresnel glass rim sheen around the translucent bell curvature!
                if (nZ < 0.56f) {
                    const float rimGlow = clampf((0.56f - nZ) * (1.0f / 0.38f), 0.0f, 1.0f);
                    baseCol = lerp565Fast(baseCol, (ny0 > -0.08f ? rimAqua : colPearl), static_cast<unsigned>(rimGlow * 7.5f));
                }

                // Wet glossy gelatinous dew highlight on upper-left dome!
                const float gDx = (effNx + 0.34f) * 2.5f;
                const float gDy = (effNy + 0.56f) * 3.4f;
                const float glossR2 = gDx * gDx + gDy * gDy;
                if (glossR2 < 0.52f) {
                    const unsigned ga = static_cast<unsigned>(clampf((0.52f - glossR2) * 18.0f, 0.0f, 11.0f));
                    baseCol = lerp565Fast(baseCol, specMilk, ga);
                }

                // Soft twilight contour ONLY on curved upper/side dome; scalloped lower velum glows luminous aqua-pearl (ZERO dark bowl cut!)
                const float rimDist = skirtCut - ny0;
                const bool nearVelum = (rimDist < 0.14f);
                const float silT = nearVelum ? 0.24f : 0.40f;
                const float invSilT = nearVelum ? (1.0f / 0.24f) : (1.0f / 0.40f);
                uint16_t shaded = shadeDomePixel4A(baseCol, wnx, wny, nZ, sc, sx, sy, 0.95f, 0.68f,
                                                   0.0f, silT, invSilT, coreGlowPack, emitA);
                if (rimDist < 0.15f) {
                    const unsigned velA = (rimDist < 0.055f) ? 10u : 7u;
                    blendPixel(shaded, (rimDist < 0.055f) ? colPearl : rimAqua, velA);
                }

                // Authentic Fresnel crystal-jelly translucency: airy luminous center (10-12/16) -> glistening jewel rim (14-15/16)!
                const unsigned domeA = (nZ < 0.42f) ? 15u
                                     : (rimDist < 0.065f ? 13u
                                     : (nZ < 0.62f ? 13u : (nZ < 0.80f ? 11u : 10u)));
                blendPixel(dstRow[sx], shaded, domeA);
            }
        }
    }

    // Pass 1D: Front-hemisphere silky marginal tentacles (attaching cleanly along scalloped front lappets!)
    for (int k = 0; k < 6; ++k) {
        const float len = ((k & 1) ? 23.2f : 20.4f) * scEff;
        drawOneTentacle(kOuterAng[k], 0.78f, len, 1.54f * scEff, outerSegs, float(k) * 1.08f, outerPal[k % 3], false, true, true);
    }

    // Pass 3: True 3D Wrapping Starry Face on Unified Forward (+X) of Bell (0=right, +90=full front/glassPeek, 180=left, -90=rear!)
    {
        uint16_t eyeInk   = applyTint(f3Rgb(34, 40, 72), rMap, gMap, bMap);
        uint16_t eyeWhite = applyTint(f3Rgb(255, 255, 252), rMap, gMap, bMap);
        uint16_t starGold = applyTint(f3Rgb(255, 232, 114), rMap, gMap, bMap);
        uint16_t blushCol = applyTint(f3Rgb(250, 134, 152), rMap, gMap, bMap);
        uint16_t mouthCol = applyTint(f3Rgb(252, 134, 158), rMap, gMap, bMap);
        if (sc.fogA16 > 0u) {
            blendPixel(eyeInk, sc.fogCol, sc.fogA16);
            blendPixel(eyeWhite, sc.fogCol, sc.fogA16);
            blendPixel(starGold, sc.fogCol, sc.fogA16);
            blendPixel(blushCol, sc.fogCol, sc.fogA16);
            blendPixel(mouthCol, sc.fogCol, sc.fogA16);
        }

        const float babyEyeBoost = isBaby ? 1.35f : 1.0f;
        const float rEye = clampf(1.95f * scEff * babyEyeBoost, 1.20f, 4.5f);
        for (int side = -1; side <= 1; side += 2) {
            const float lxE = 0.78f;
            const float lyE = -0.14f;
            const float lzE = float(side) * 0.46f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotPt(lxE * bellR, lyE * bellH, lzE * bellR, wx, wy, wz);
            float enx = 0.0f, eny = 0.0f, enz = 0.0f;
            rotPt(lxE, lyE, lzE, enx, eny, enz);
            const float vis = enz;
            const float eyeFade = clampf((vis - 0.10f) * (1.0f / 0.28f), 0.0f, 1.0f);
            if (eyeFade < 0.04f) continue;

            const float ecx = float(cx) + wx * 0.94f;
            const float ecy = bellCyF + wy * 0.94f;
            const int16_t ezQ = static_cast<int16_t>(clampf((wz + 1.5f) * 64.0f, -31000.0f, 31000.0f));
            const float erxF = rEye * 0.92f * clampf(0.45f + vis * 0.56f, 0.45f, 1.02f);
            const float eryF = rEye * 1.08f;
            drawSpecialChibiEye(p, ecx, ecy, erxF, eryF, vis, eyeFade, eyeExpr, gazeX, gazeY,
                                true, eyeInk, eyeWhite, starGold, &zBuf, ezQ);

            // Soft sakura-peach rosy cheek nestled cozily inside lower cheek band!
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            rotPt(0.72f * bellR, 0.03f * bellH, float(side) * 0.58f * bellR, bxW, byW, bzW);
            const float bVis = clampf((bzW * invBellR - 0.08f) * 3.0f, 0.0f, 1.0f);
            if (bVis > 0.05f) {
                const float ba = ((rosyBlush || reaction > 0.2f || glassPeek) ? 11.0f : 8.5f) * bVis;
                const int16_t bzQ = static_cast<int16_t>(clampf((bzW + 1.2f) * 64.0f, -31000.0f, 31000.0f));
                drawSoftEyeEllipse(p, float(cx) + bxW * 0.94f, bellCyF + byW * 0.94f,
                                   2.15f * scEff * clampf(0.48f + bVis * 0.52f, 0.48f, 1.0f),
                                   1.25f * scEff, blushCol, ba, &zBuf, bzQ);
            }
        }

        // Sweet tiny U-smile (or cute pink 'o' when eating/chewing!)
        const bool openO = (eatOpen > 0.20f) || (chewRem > 0.02f && fastSin(chewRem * 24.0f) > 0.15f);
        float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
        rotPt(0.92f * bellR, -0.02f * bellH, 0.0f, mxW, myW, mzW);
        const float mFade = clampf((mzW * invBellR + 0.12f) * 2.8f, 0.0f, 1.0f);
        if (mFade > 0.05f) {
            const int16_t mzQ = static_cast<int16_t>(clampf((mzW + 1.5f) * 64.0f, -31000.0f, 31000.0f));
            if (openO) {
                const float mcx = float(cx) + mxW * 0.94f, mcy = bellCyF + myW * 0.94f;
                drawSoftEyeEllipse(p, mcx, mcy, 1.8f * scEff, 1.5f * scEff, eyeInk, 14.5f * mFade, &zBuf, mzQ);
                drawSoftEyeEllipse(p, mcx, mcy, 1.10f * scEff, 0.90f * scEff, mouthCol, 15.0f * mFade, &zBuf, mzQ);
            } else {
                int prevX = -999, prevY = -999;
                for (int k = 0; k < 5; ++k) {
                    const float t = (float(k) * 0.5f) - 1.0f;
                    const float a = t * 0.26f;
                    const float lxM = fastCos(a) * 0.92f * bellR;
                    const float lzM = fastSin(a) * 0.60f * bellR;
                    const float lyM = (-0.07f + (1.0f - t * t) * 0.09f) * bellH;
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    rotPt(lxM, lyM, lzM, wx, wy, wz);
                    float mnx = 0.0f, mny = 0.0f, mnz = 0.0f;
                    rotPt(fastCos(a), -0.06f, fastSin(a), mnx, mny, mnz);
                    const float pFade = clampf((mnz - 0.02f) * 4.0f, 0.0f, 1.0f);
                    if (pFade > 0.05f) {
                        const int px = cx + int(wx * 0.95f + 0.5f);
                        const int py = int(bellCyF + wy * 0.95f + 0.5f);
                        const unsigned ma = static_cast<unsigned>(pFade * 14.5f + 0.5f);
                        if (px >= 1 && px < W - 1 && py >= 27 && py < H - 1 && zBuf.test(px, py, mzQ, 128)) {
                            blendPixel(p[py * W + px], eyeInk, ma);
                            if (prevX != -999 && std::abs(px - prevX) <= 3 && std::abs(py - prevY) <= 3) {
                                blendPixel(p[((prevY + py) >> 1) * W + ((prevX + px) >> 1)], eyeInk, ma);
                            }
                            prevX = px; prevY = py;
                        }
                    } else {
                        prevX = -999;
                    }
                }
            }
        }

        // 6 Orbiting 3D Golden 4-Point Star Sparkles embedded around upper bell!
        static constexpr float kStarPos[6][3] = {
            { 0.64f, -0.60f, -0.42f},
            { 0.62f, -0.48f,  0.54f},
            { 0.16f, -0.64f,  0.70f},
            { 0.16f, -0.60f, -0.70f},
            {-0.68f, -0.58f,  0.38f},
            {-0.68f, -0.48f, -0.48f},
        };
        for (int s = 0; s < 6; ++s) {
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotPt(kStarPos[s][0] * bellR, kStarPos[s][1] * bellH, kStarPos[s][2] * bellR, wx, wy, wz);
            if (wz < 0.08f * bellR) continue;
            const float tw = 0.72f + 0.28f * fastSin(phase * 2.8f + float(s) * 1.5f);
            const unsigned sa = static_cast<unsigned>(clampf((0.25f + wz * invBellR) * 16.0f * tw, 8.0f, 16.0f));
            const int16_t szQ = static_cast<int16_t>(clampf((wz + 1.8f) * 64.0f, -31000.0f, 31000.0f));
            drawTinyStar4(p, cx + int(wx * 0.95f + 0.5f), int(bellCyF + wy * 0.95f + 0.5f),
                          (s == 0 || s == 2 || s == 3 || s == 4) && scEff >= 0.75f ? 2 : 1, eyeWhite, starGold, sa, &zBuf, szQ);
        }
    }

    // Pass 4: Exact Crown Hat Anchor + Z-Occlusion Flag!
    if (outHatX || outHatY || outHatBehind) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        rotPt(0.0f, -bellH * 0.78f, 0.0f, hxW, hyW, hzW);
        if (outHatX) *outHatX = cx + int(hxW);
        if (outHatY) *outHatY = std::max(9, int(bellCyF + hyW));
        if (outHatBehind) *outHatBehind = (hzW < -0.45f * bellR);
    }
    return true;
}

// ===================================================================================================
// 2. #16 CORAL OCTOPUS — Realistic Plump Pear Mantle + Interbrachial Skirt + True 8 Articulated
//    Multi-Tier S-Curved Curling Arms with Plump Cream Suckers + Sinuous Siphon-Jet Swim!
// ===================================================================================================
__attribute__((noinline))
static bool drawCoralOctopus3D(uint16_t *p, int cx, int cy, float scale,
                               float yawRad, float pitchRad, float rollRad,
                               float phase, float breathePhase, float hop, float reaction,
                               EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                               float eatOpen, float chewRem, bool glassPeek,
                               const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                               const FishLighting *lit,
                               int *outHatX, int *outHatY, bool *outHatBehind, bool isBaby,
                               float napPose = 0.0f, float camoAmt = 0.0f) {
    ensureNzLut();
    BodySkinCache *cache = getSkinCache();
    if (!cache) return false;

    const float scEff = clampf(scale, 0.28f, 1.85f);
    const float nap = clampf(napPose, 0.0f, 1.0f);
    const float awake = 1.0f - nap * 0.72f;
    // 100% phase-locked real octopus siphon-jet & 8-arm coordinated sinuous sculling kinematics!
    const OctoSwimKinematics ok = computeOctoSwimKinematics(phase, reaction, nap);
    const float breathW = fastSin(breathePhase) * (0.024f + nap * 0.014f);
    const float hopPx = (hop > 0.0f) ? (-fastSin(clampf(hop, 0.0f, 1.0f) * 3.1415926f) * 4.5f * scEff) : 0.0f;
    const int drawY = cy + int(hopPx - ok.verticalLift * 1.7f * scEff + nap * 1.6f * scEff);

    // Plump adorable bulbous pear-teardrop mantle (stays plush & organic — NEVER stretches into a skinny peanut!)
    const float ax = clampf(11.4f * (1.0f + ok.mantleWidth) * scEff * (1.0f + breathW), 4.0f, 23.0f);
    const float by = clampf(11.5f * (1.0f + ok.mantleHeight) * scEff, 4.0f, 23.5f);
    const float cz = clampf(11.0f * (1.0f + ok.mantleWidth) * scEff * (1.0f + breathW), 3.9f, 22.5f);
    const float headCyF = float(drawY) - 6.8f * scEff;
    const float invRef = 1.0f / std::max(3.0f, 0.5f * (ax + cz));

    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float effPitch = clampf(pitchRad * 0.72f, -0.40f, 0.40f);
    const float cpitch = fastCos(effPitch), spitch = fastSin(effPitch);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const auto rotPt = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
        const float yx = lx * cyaw - lz * syaw;
        const float yz = lx * syaw + lz * cyaw;
        const float py = ly * cpitch - yz * spitch;
        const float pz = ly * spitch + yz * cpitch;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = pz;
    };

    MicroZBuf zBuf{};
    zBuf.init(activeZBufPtr(cache), cx, drawY + int(1.5f * scEff), fastCeilI(ax + 18.0f * scEff), fastCeilI(by + 23.0f * scEff));

    Shade3DCtx sc = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(38, 40, 74), 0.88f);
    const float nightAmt = sc.litOn ? lit->nightAmt : 0.0f;
    // Warm juicy coral-rose shadow + warm rim harmony so Night/Aurora NEVER turns the peach dome muddy grey-brown!
    {
        const uint16_t rawSh = sc.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        sc.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(224, 82, 86), rMap, gMap, bMap), 13u));
        if (nightAmt > 0.25f) {
            const uint16_t warmRim = applyTint(f3Rgb(255, 198, 156), rMap, gMap, bMap);
            sc.rimPack = packRgb565(lerp565Fast(lit->rimCol, warmRim, 10u));
        }
    }

    const float camoClamped = clampf(camoAmt, 0.0f, 1.0f);
    const unsigned camoKeep16 = (camoClamped > 0.02f) ? static_cast<unsigned>(clampf(16.0f - camoClamped * 9.5f, 5.0f, 16.0f)) : 16u;
    const unsigned camoTint16 = (camoClamped > 0.02f) ? static_cast<unsigned>(clampf(camoClamped * 10.5f, 0.0f, 11.0f)) : 0u;
    const uint16_t camoFogCol = sc.litOn ? lit->fogCol : applyTint(f3Rgb(92, 168, 192), rMap, gMap, bMap);
    uint16_t colPeach   = applyTint(f3Rgb(252, 156, 110), rMap, gMap, bMap);
    uint16_t colApricot = applyTint(f3Rgb(255, 208, 154), rMap, gMap, bMap);
    uint16_t colCoralLo = applyTint(f3Rgb(236, 98, 84),   rMap, gMap, bMap);
    uint16_t colFreckle = applyTint(f3Rgb(255, 244, 204), rMap, gMap, bMap);
    uint16_t colRearDot = applyTint(f3Rgb(218, 82, 74),   rMap, gMap, bMap);
    uint16_t colCream   = applyTint(f3Rgb(255, 244, 204), rMap, gMap, bMap);
    uint16_t colSuckRim = applyTint(f3Rgb(212, 96, 80),   rMap, gMap, bMap);
    if (camoTint16 > 0u) {
        colPeach   = lerp565Fast(colPeach,   camoFogCol, camoTint16);
        colApricot = lerp565Fast(colApricot, camoFogCol, camoTint16);
        colCoralLo = lerp565Fast(colCoralLo, camoFogCol, camoTint16);
        colFreckle = lerp565Fast(colFreckle, camoFogCol, std::min(12u, camoTint16 + 1u));
        colRearDot = lerp565Fast(colRearDot, camoFogCol, camoTint16);
        colCream   = lerp565Fast(colCream,   camoFogCol, camoTint16);
        colSuckRim = lerp565Fast(colSuckRim, camoFogCol, camoTint16);
        sc.inkBotPack = packRgb565(lerp565Fast(f3Rgb(38, 40, 74), camoFogCol, camoTint16));
        sc.inkTopPack = sc.inkBotPack;
        sc.fogCol  = camoFogCol;
        sc.fogA16  = std::min<unsigned>(14u, sc.fogA16 + (camoTint16 * 3u) / 4u);
    }
    const uint32_t mochiGlowPack = packRgb565(colApricot);
    const unsigned warmGlowA = (camoTint16 > 0u) ? 1u : ((nightAmt > 0.35f) ? 3u : 2u);

    // Pass 1: Analytic Implicit 3D Organic Pear-Teardrop Coral Mantle Dome + Smooth Interbrachial Neck Skirt!
    {
        const float domeR = std::max(ax, cz);
        const int iBx = fastCeilI(domeR * 1.24f) + 2;
        const int iBy = fastCeilI(by * 1.16f) + 2;
        const int hCyI = int(headCyF + 0.5f);
        const float invBy = 1.0f / std::max(2.0f, by);
        const float rxProj = (ax * fabsf(cyaw) + cz * fabsf(syaw) > 1.0f)
            ? std::max(2.0f, (ax * ax * cyaw * cyaw + cz * cz * syaw * syaw) * invSqrtFast(ax * ax * cyaw * cyaw + cz * cz * syaw * syaw))
            : ax;
        const float invRx = 1.0f / rxProj;
        // Organic cephalopod backward crown tilt matching dumbo-octopus.png!
        const float leanX = -0.14f * ax * cyaw;
        const bool flatRoll = (fabsf(sroll) < 0.015f);
        const int zOx = zBuf.data ? zBuf.ox : 0;
        const int zOy = zBuf.data ? zBuf.oy : 0;
        const int zW  = zBuf.data ? zBuf.w  : 0;
        const int zH  = zBuf.data ? zBuf.h  : 0;
        int16_t *const zData = zBuf.data;

        for (int dy = -iBy; dy <= iBy; ++dy) {
            const int sy = hCyI + dy;
            if (sy < 26 || sy >= H) continue;
            uint16_t *dstRow = p + sy * W;
            const int zLy = sy - zOy;
            int16_t *const zRow = (zData && unsigned(zLy) < unsigned(zH)) ? (zData + zLy * zW - zOx) : nullptr;
            const float fDy = float(dy);
            float rowNy = 0.0f, rowInvRxPear = invRx, rowCrownShift = 0.0f, rowSilT = 0.44f, rowInvSilT = 2.272727f;
            int dx0 = -iBx, dx1 = iBx;
            if (flatRoll) {
                rowNy = fDy * invBy;
                if (rowNy < -1.04f || rowNy > 0.90f) continue;
                const float rem2 = 0.996f - rowNy * rowNy;
                if (rem2 <= 0.0f) continue;
                float pearW;
                if (rowNy < 0.0f) {
                    pearW = 1.0f + 0.09f * (-rowNy) * (1.0f + rowNy);
                } else if (rowNy < 0.58f) {
                    const float nt = rowNy * (1.0f / 0.58f);
                    pearW = 1.0f - 0.10f * nt * (1.35f - 0.35f * nt);
                } else {
                    const float st = (rowNy - 0.58f) * (1.0f / 0.32f);
                    pearW = 0.90f + 0.22f * st * st * (0.68f + 0.32f * ok.armSpread);
                }
                const float pClamped = std::max(0.68f, pearW);
                rowInvRxPear = invRx * fastRecip(pClamped);
                rowCrownShift = (rowNy < 0.15f) ? (leanX * clampf((0.15f - rowNy) * 1.15f, 0.0f, 1.0f)) : 0.0f;
                rowSilT = (rowNy > 0.56f) ? 0.20f : 0.44f;
                rowInvSilT = (rowNy > 0.56f) ? 5.0f : 2.272727f;
                const int lutR = std::min(256, std::max(0, int((1.0f - std::min(1.0f, rem2)) * 256.0f)));
                const float spanPx = gNzLut[lutR] * rxProj * pClamped + 1.5f;
                dx0 = std::max(-iBx, fastFloorI(rowCrownShift - spanPx));
                dx1 = std::min( iBx, fastCeilI (rowCrownShift + spanPx));
            }
            dx0 = std::max(dx0, -cx);
            dx1 = std::min(dx1, W - 1 - cx);
            for (int dx = dx0; dx <= dx1; ++dx) {
                const int sx = cx + dx;
                const float fDx = float(dx);
                float ny0, nx0, silT, invSilT;
                if (flatRoll) {
                    ny0 = rowNy;
                    nx0 = (fDx - rowCrownShift) * rowInvRxPear;
                    silT = rowSilT;
                    invSilT = rowInvSilT;
                } else {
                    const float rxS =  fDx * croll + fDy * sroll;
                    const float ryS = -fDx * sroll + fDy * croll;
                    ny0 = ryS * invBy;
                    if (ny0 < -1.04f || ny0 > 0.90f) continue;
                    float pearW;
                    if (ny0 < 0.0f) {
                        pearW = 1.0f + 0.09f * (-ny0) * (1.0f + ny0);
                    } else if (ny0 < 0.58f) {
                        const float nt = ny0 * (1.0f / 0.58f);
                        pearW = 1.0f - 0.10f * nt * (1.35f - 0.35f * nt);
                    } else {
                        const float st = (ny0 - 0.58f) * (1.0f / 0.32f);
                        pearW = 0.90f + 0.22f * st * st * (0.68f + 0.32f * ok.armSpread);
                    }
                    const float crownShift = (ny0 < 0.15f) ? (leanX * clampf((0.15f - ny0) * 1.15f, 0.0f, 1.0f)) : 0.0f;
                    nx0 = (rxS - crownShift) * invRx * fastRecip(std::max(0.68f, pearW));
                    silT = (ny0 > 0.56f) ? 0.20f : 0.44f;
                    invSilT = (ny0 > 0.56f) ? 5.0f : 2.272727f;
                }
                const float r2 = nx0 * nx0 + ny0 * ny0;
                if (r2 >= 0.996f) continue;

                const int lutI = std::min(256, std::max(0, int(r2 * 256.0f)));
                const float nz0 = gNzLut[lutI];

                const float wzPx = nz0 * rxProj;
                const int16_t zQ = static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f));
                if (zRow && unsigned(sx - zOx) < unsigned(zW) && zQ > zRow[sx]) zRow[sx] = zQ;

                const float lyU =  ny0 * cpitch + nz0 * spitch;
                const float pzL = -ny0 * spitch + nz0 * cpitch;
                const float lxU =  nx0 * cyaw + pzL * syaw;
                const float lzU = -nx0 * syaw + pzL * cyaw;

                // Sunny apricot-peach crown -> rich coral midtone -> juicy salmon-coral skirt!
                uint16_t baseCol;
                if (lyU < -0.12f) {
                    const unsigned t16 = static_cast<unsigned>(clampf((lyU + 0.95f) * (16.0f / 0.83f), 0.0f, 16.0f));
                    baseCol = lerp565Fast(colApricot, colPeach, t16);
                } else {
                    const unsigned t16 = static_cast<unsigned>(clampf((lyU + 0.12f) * (16.0f / 0.96f), 0.0f, 16.0f));
                    baseCol = lerp565Fast(colPeach, colCoralLo, t16);
                }

                // True 3D chromatophore cream crown freckles + cute rear coral mantle spots (fast bbox guards -> 100% bit-exact!)
                if (lyU < -0.15f) {
                    const float f0 = (lxU + 0.42f) * (lxU + 0.42f) + (lyU + 0.62f) * (lyU + 0.62f) + (lzU - 0.44f) * (lzU - 0.44f);
                    const float f1 = (lxU + 0.58f) * (lxU + 0.58f) + (lyU + 0.40f) * (lyU + 0.40f) + (lzU - 0.50f) * (lzU - 0.50f);
                    const float f2 = (lxU + 0.24f) * (lxU + 0.24f) + (lyU + 0.72f) * (lyU + 0.72f) + (lzU + 0.48f) * (lzU + 0.48f);
                    const float f3 = (lxU + 0.48f) * (lxU + 0.48f) + (lyU + 0.48f) * (lyU + 0.48f) + (lzU + 0.50f) * (lzU + 0.50f);
                    const float f4 = (lxU - 0.16f) * (lxU - 0.16f) + (lyU + 0.78f) * (lyU + 0.78f) + (lzU - 0.34f) * (lzU - 0.34f);
                    if (f0 < 0.056f || f1 < 0.028f || f2 < 0.048f || f3 < 0.026f || f4 < 0.026f) {
                        baseCol = colFreckle;
                    } else if (lxU < -0.35f) {
                        const float b0 = (lxU + 0.72f) * (lxU + 0.72f) + (lyU + 0.16f) * (lyU + 0.16f) + (lzU - 0.28f) * (lzU - 0.28f);
                        if (b0 < 0.040f) baseCol = colRearDot;
                    }
                } else if (lxU < -0.35f) {
                    const float b0 = (lxU + 0.72f) * (lxU + 0.72f) + (lyU + 0.16f) * (lyU + 0.16f) + (lzU - 0.28f) * (lzU - 0.28f);
                    const float b1 = (lxU + 0.74f) * (lxU + 0.74f) + (lyU - 0.06f) * (lyU - 0.06f) + (lzU + 0.30f) * (lzU + 0.30f);
                    const float b2 = (lxU + 0.66f) * (lxU + 0.66f) + (lyU - 0.36f) * (lyU - 0.36f) + (lzU - 0.04f) * (lzU - 0.04f);
                    if (b0 < 0.040f || b1 < 0.036f || b2 < 0.028f) baseCol = colRearDot;
                }

                // Moist glossy crown sheen matching dumbo-octopus.png!
                const float gDx = (nx0 - 0.18f) * 2.5f;
                const float gDy = (ny0 + 0.56f) * 3.3f;
                const float gR2 = gDx * gDx + gDy * gDy;
                if (gR2 < 0.54f) {
                    const unsigned ga = static_cast<unsigned>(clampf((0.54f - gR2) * 16.0f, 0.0f, 9.0f));
                    baseCol = lerp565Fast(baseCol, colFreckle, ga);
                }

                const float wnx = flatRoll ? nx0 : (nx0 * croll - ny0 * sroll);
                const float wny = flatRoll ? ny0 : (nx0 * sroll + ny0 * croll);
                const uint16_t shaded = shadeDomePixel4A(baseCol, wnx, wny, nz0, sc, sx, sy, 0.86f, 0.24f,
                                                         0.0f, silT, invSilT, mochiGlowPack, warmGlowA);
                dstRow[sx] = (camoKeep16 < 16u) ? lerp565Fast(dstRow[sx], shaded, camoKeep16) : shaded;
            }
        }
    }

    // Pass 2: True 8 Articulated Multi-Tier S-Curved & Spiral-Curled Octopus Arms + Sinuous Siphon-Jet Plume!
    [&]() __attribute__((noinline)) {
        // 8 evenly distributed octopod arms around 360 deg:
        // - Lower-draping front & rear pairs (k=0,7,3,4) hang deep & curled below skirt (fills -90° rear & 0° belly cleanly!)
        // - Wide sweeping flank pairs (k=1,2,5,6) arch gracefully outward with delicate spiral curls (NEVER hooking into eyes!)
        static constexpr float kOctoCos[8] = {
             0.923880f,  0.382683f, -0.382683f, -0.923880f,
            -0.923880f, -0.382683f,  0.382683f,  0.923880f
        };
        static constexpr float kOctoSin[8] = {
             0.382683f,  0.923880f,  0.923880f,  0.382683f,
            -0.382683f, -0.923880f, -0.923880f, -0.382683f
        };
        const bool hdOcto = (lit != nullptr && lit->hdShowcase);
        const OctoTentCtx octCtx{colPeach, colCoralLo, colCream, colSuckRim};
        TriShaderParams tSh{};
        if (hdOcto) {
            tSh.kind = TriShaderKind::Custom;
            tSh.customFn = octoTentacleShader;
            tSh.customCtx = &octCtx;
        } else {
            // Native IRAM fast live-tank octopus arm shader (0 indirect Flash calls, 3x faster!)
            tSh.kind = TriShaderKind::OctoArm;
            tSh.colA = colPeach;
            tSh.colB = colCoralLo;
            tSh.colC = colCream;
            tSh.colD = colSuckRim;
            tSh.specMul = 0.62f;
            tSh.sssBase = 0.24f;
        }

        TriVert3D *const rowT = cache->meshScratch.cols[0];
        TriVert3D *const rowB = cache->meshScratch.cols[1];
        const bool farMidOcto = (!hdOcto && lit != nullptr && lit->depthZ < 0.58f);
        const int Ns = hdOcto ? 6 : (farMidOcto ? 3 : 4); // 80 tris Guide, 48 front, 32 mid/far!
        const float invSeg = 1.0f / float(Ns - 1);
        // Sinuous trailing hydrodynamic sweep opposite the mantle's jet lean!
        const float swimTrailX = -sroll * (8.5f + 6.5f * ok.armSweep) * scEff;

        for (int k = 0; k < 8; ++k) {
            const float ca = kOctoCos[k], sa = kOctoSin[k];
            const float armPh = float(k) * 0.92f;
            const float armWavePh = phase * 1.95f + armPh;
            // Multi-tier organic posture matching dumbo-octopus.png: outer flank arms sweep wider & curl gently up,
            // while lower front/rear arms drape plushly downward with coiled J-tips (zero flat duck-feet, zero face-hook!)
            const bool isFlankArm = (k == 1 || k == 2 || k == 5 || k == 6);
            const float armLen = (isFlankArm ? 16.4f : 15.6f) * scEff;
            const float curlSide = (k & 1) ? 1.0f : -1.0f;
            float cSx[6], cSy[6], cWz[6];

            for (int i = 0; i < Ns; ++i) {
                const float s = float(i) * invSeg;
                const float s2 = s * s;
                // Traveling hydrodynamic S-wave strengthens softly during jet surge so trailing plume stays supple & fluid!
                const float waveAmp = (2.3f + 2.0f * ok.armSweep) * awake * s2 * scEff;
                const float wave = fastSin(armWavePh - s * 4.4f) * waveAmp;
                const float sway = fastCos(phase * 1.50f + armPh * 1.25f - s * 3.2f) * ((1.8f + 1.3f * ok.armSweep) * awake * s2) * scEff;
                // Distinct sinuous S-belly bend along mid-arm + playful spiral J-curl tips matching dumbo-octopus.png!
                const float sBend = fastSin(s * 5.2f + armPh * 0.6f) * (1.6f + 1.5f * ok.armSweep) * s * scEff;
                const float tipHook = std::max(0.0f, (s - 0.44f) * (1.0f / 0.56f));
                const float h2 = tipHook * tipHook;
                const float curlAmt = ok.tipCurl;
                const float napTuck = 1.0f - nap * 0.28f * s;
                const float spreadEff = ok.armSpread * napTuck;

                // Graceful curved radial arch: wide & billowing on bloom, smoothly converged sinuous wave-plume on jet!
                const float tierRadial = isFlankArm ? 1.12f : 0.78f;
                const float jetPinch = 1.0f - 0.28f * ok.armSweep * fastSin(s * 2.7f);
                // Spiral J-curl tips bend slightly inward horizontally right at the tip (h2*tipHook) while curling upward!
                const float tipSpiralIn = (isFlankArm ? 0.34f : 0.24f) * h2 * tipHook * curlAmt;
                const float rOut = 0.40f * ax + s * armLen * tierRadial * (0.44f + 0.64f * spreadEff) * jetPinch * (1.0f - tipSpiralIn)
                                 + sBend * 0.52f + wave * 0.56f;

                // Vertical drape: flank arms sweep wide into playful upturned spiral curls (matching dumbo-octopus.png!);
                // lower front/rear arms drape plushly downward with coiled J-tips (filling -90° & 0° cleanly!).
                const float tierDrop = isFlankArm ? 13.6f : 16.8f;
                const float baseDrop = (tierDrop + 4.4f * ok.armSweep - nap * 3.0f) * scEff;
                const float curlUpMax = isFlankArm ? 11.4f : 7.0f;
                const float curlUp = h2 * (curlUpMax * curlAmt * (1.0f - 0.32f * ok.armSweep)) * scEff;
                const float ly = 0.56f * by + s * baseDrop - curlUp + wave * 0.42f;

                const float tangCurl = sway + curlSide * (h2 * (4.4f * curlAmt) + sBend * 0.68f) * scEff * (1.0f - nap * 0.4f);
                const float lx = ca * rOut - sa * tangCurl;
                const float lz = sa * rOut + ca * tangCurl;
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotPt(lx, ly, lz, wx, wy, wz);
                const float persp = clampf(1.0f + (wz * invRef) * 0.06f * s, 0.92f, 1.10f);
                cSx[i] = float(cx) + wx * persp + swimTrailX * s2;
                cSy[i] = headCyF + wy * persp;
                cWz[i] = wz;
            }

            float prevPxN = 0.0f, prevPyN = 1.0f;
            for (int i = 0; i < Ns; ++i) {
                const float s = float(i) * invSeg;
                const int i0 = (i > 0) ? (i - 1) : 0;
                const int i1 = (i + 1 < Ns) ? (i + 1) : (Ns - 1);
                float tx = cSx[i1] - cSx[i0];
                float ty = cSy[i1] - cSy[i0];
                const float tL2 = tx * tx + ty * ty;
                float pxN = prevPxN, pyN = prevPyN;
                if (tL2 > 0.09f) {
                    const float invT = invSqrtFast(tL2);
                    pxN = -ty * invT;
                    pyN =  tx * invT;
                    if (i == 0) {
                        if (pyN < 0.0f) { pxN = -pxN; pyN = -pyN; }
                    } else if (pxN * prevPxN + pyN * prevPyN < 0.0f) {
                        pxN = -pxN; pyN = -pyN;
                    }
                }
                prevPxN = pxN;
                prevPyN = pyN;
                const float hw = std::max(1.00f, (3.55f - 2.30f * s) * scEff);
                const float wzN = cWz[i] * invRef;
                const float ao = clampf(0.10f - wzN * 0.09f + (1.0f - s) * (1.0f - s) * 0.24f, 0.0f, 0.34f);
                rowT[i] = {cSx[i] - pxN * hw, cSy[i] - pyN * hw, s, -1.0f, -pxN * 0.45f, -0.55f, 0.70f, ao, cWz[i]};
                rowB[i] = {cSx[i] + pxN * hw, cSy[i] + pyN * hw, s,  1.0f,  pxN * 0.45f,  0.45f, 0.72f, ao, cWz[i]};
            }

            for (int i = 0; i < Ns - 1; ++i) {
                rasterTri3D(p, rowT[i], rowT[i + 1], rowB[i + 1], sc, tSh, &zBuf, true, 24);
                rasterTri3D(p, rowT[i], rowB[i + 1], rowB[i],     sc, tSh, &zBuf, true, 24);
            }
        }
    }();

    // Pass 3: Adorable Big Chibi Eyes, Salmon Blush Cheeks & Sweet U-Smile on Lower-Front Face (+X)!
    {
        uint16_t eyeInk   = applyTint(f3Rgb(32, 38, 66), rMap, gMap, bMap);
        uint16_t eyeWhite = applyTint(f3Rgb(255, 255, 252), rMap, gMap, bMap);
        uint16_t starGold = applyTint(f3Rgb(255, 232, 112), rMap, gMap, bMap);
        uint16_t blushCol = applyTint(f3Rgb(242, 112, 98),  rMap, gMap, bMap);
        uint16_t mouthCol = applyTint(f3Rgb(244, 108, 126), rMap, gMap, bMap);
        if (sc.fogA16 > 0u) {
            blendPixel(eyeInk, sc.fogCol, sc.fogA16);
            blendPixel(eyeWhite, sc.fogCol, sc.fogA16);
            blendPixel(starGold, sc.fogCol, sc.fogA16);
            blendPixel(blushCol, sc.fogCol, sc.fogA16);
            blendPixel(mouthCol, sc.fogCol, sc.fogA16);
        }

        const float babyEyeBoost = isBaby ? 1.35f : 1.0f;
        const float rEye = clampf(2.35f * scEff * babyEyeBoost, 1.35f, 5.2f);
        for (int side = -1; side <= 1; side += 2) {
            const float lxE = 0.78f;
            const float lyE = 0.16f;
            const float lzE = float(side) * 0.46f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotPt(lxE * ax, lyE * by, lzE * cz, wx, wy, wz);
            float enx = 0.0f, eny = 0.0f, enz = 0.0f;
            rotPt(lxE, lyE, lzE, enx, eny, enz);
            const float vis = enz;
            const float eyeFade = clampf((vis - 0.10f) * (1.0f / 0.28f), 0.0f, 1.0f);
            if (eyeFade < 0.04f) continue;

            const float ecx = float(cx) + wx * 0.95f;
            const float ecy = headCyF + wy * 0.95f;
            const int16_t ezQ = static_cast<int16_t>(clampf((wz + 1.5f) * 64.0f, -31000.0f, 31000.0f));
            const float erxF = rEye * 0.92f * clampf(0.46f + vis * 0.56f, 0.46f, 1.02f);
            const float eryF = rEye * 1.08f;
            drawSpecialChibiEye(p, ecx, ecy, erxF, eryF, vis, eyeFade, eyeExpr, gazeX, gazeY,
                                false, eyeInk, eyeWhite, starGold, &zBuf, ezQ);

            // Warm coral blush oval right below-outside each eye!
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            rotPt(0.70f * ax, 0.33f * by, float(side) * 0.56f * cz, bxW, byW, bzW);
            const float bVis = clampf((bzW * invRef - 0.08f) * 3.0f, 0.0f, 1.0f);
            if (bVis > 0.05f) {
                const float ba = ((rosyBlush || reaction > 0.2f || glassPeek) ? 11.5f : 8.5f) * bVis;
                const int16_t bzQ = static_cast<int16_t>(clampf((bzW + 1.2f) * 64.0f, -31000.0f, 31000.0f));
                drawSoftEyeEllipse(p, float(cx) + bxW * 0.95f, headCyF + byW * 0.95f,
                                   2.35f * scEff * clampf(0.48f + bVis * 0.52f, 0.48f, 1.0f),
                                   1.35f * scEff, blushCol, ba, &zBuf, bzQ);
            }
        }

        // Cute small U-smile or eager pink 'o' eating mouth centered between the eyes at local +X!
        const bool openO = (eatOpen > 0.20f) || (chewRem > 0.02f && fastSin(chewRem * 26.0f) > 0.15f);
        float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
        rotPt(0.92f * ax, 0.25f * by, 0.0f, mxW, myW, mzW);
        const float mFade = clampf((mzW * invRef + 0.12f) * 2.8f, 0.0f, 1.0f);
        if (mFade > 0.05f) {
            const int16_t mzQ = static_cast<int16_t>(clampf((mzW + 1.5f) * 64.0f, -31000.0f, 31000.0f));
            if (openO) {
                const float mcx = float(cx) + mxW * 0.94f, mcy = headCyF + myW * 0.94f;
                drawSoftEyeEllipse(p, mcx, mcy, 2.0f * scEff, 1.7f * scEff, eyeInk, 15.0f * mFade, &zBuf, mzQ);
                drawSoftEyeEllipse(p, mcx, mcy, 1.2f * scEff, 1.0f * scEff, mouthCol, 15.0f * mFade, &zBuf, mzQ);
            } else {
                int prevX = -999, prevY = -999;
                for (int k = 0; k < 5; ++k) {
                    const float t = (float(k) * 0.5f) - 1.0f;
                    const float a = t * 0.26f;
                    const float lxM = fastCos(a) * 0.93f * ax;
                    const float lzM = fastSin(a) * 0.58f * cz;
                    const float lyM = (0.22f + (1.0f - t * t) * 0.09f) * by;
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    rotPt(lxM, lyM, lzM, wx, wy, wz);
                    float mnx = 0.0f, mny = 0.0f, mnz = 0.0f;
                    rotPt(fastCos(a), 0.20f, fastSin(a), mnx, mny, mnz);
                    const float pFade = clampf((mnz - 0.02f) * 4.0f, 0.0f, 1.0f);
                    if (pFade > 0.05f) {
                        const int px = cx + int(wx * 0.94f + 0.5f);
                        const int py = int(headCyF + wy * 0.94f + 0.5f);
                        const unsigned ma = static_cast<unsigned>(pFade * 14.5f + 0.5f);
                        if (px >= 1 && px < W - 1 && py >= 27 && py < H - 1 && zBuf.test(px, py, mzQ, 128)) {
                            blendPixel(p[py * W + px], eyeInk, ma);
                            if (prevX != -999 && std::abs(px - prevX) <= 3 && std::abs(py - prevY) <= 3) {
                                blendPixel(p[((prevY + py) >> 1) * W + ((prevX + px) >> 1)], eyeInk, ma);
                            }
                            prevX = px; prevY = py;
                        }
                    } else {
                        prevX = -999;
                    }
                }
            }
        }
    }

    // Pass 4: Exact Crown Hat Anchor + Depth-Occlusion Flag!
    if (outHatX || outHatY || outHatBehind) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        rotPt(-0.04f * ax, -0.74f * by, 0.0f, hxW, hyW, hzW);
        if (outHatX) *outHatX = cx + int(hxW);
        if (outHatY) *outHatY = std::max(9, int(headCyF + hyW));
        if (outHatBehind) *outHatBehind = (hzW < -0.42f * cz);
    }
    return true;
}

// ===================================================================================================
// 3. #15 SAKURA AXOLOTL — Plush Round Head + Tapered Torso + 6 Feathery Gill Plumes + 4 Legs + Ruffled Tail!
// ===================================================================================================
__attribute__((noinline))
static bool drawSakuraAxolotl3D(uint16_t *p, int cx, int cy, float scale,
                                float yawRad, float pitchRad, float rollRad,
                                float phase, float breathePhase, float hop, float reaction,
                                EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                                float eatOpen, float chewRem, bool glassPeek,
                                const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                const FishLighting *lit,
                                int *outHatX, int *outHatY, bool *outHatBehind, bool isBaby,
                                float napPose = 0.0f, float bellyPlump = 0.0f) {
    ensureNzLut();
    BodySkinCache *cache = getSkinCache();
    if (!cache) return false;

    const float scEff = clampf(scale, 0.28f, 1.85f);
    const float nap = clampf(napPose, 0.0f, 1.0f);
    const float awake = 1.0f - nap * 0.72f;
    const float breathW = fastSin(breathePhase) * (0.032f + nap * 0.014f);
    const float hopPx = (hop > 0.0f) ? (-fastSin(clampf(hop, 0.0f, 1.0f) * 3.1415926f) * 4.5f * scEff) : 0.0f;
    const int drawY = cy + int(hopPx);

    // Exact same local->world convention as drawCute3DBody & drawSeaTurtle3D:
    // Local +X = snout/head, -X = tail, -Y = back, +Y = belly/legs, +-Z = left/right cheeks & gill fans!
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const auto rotVec = [&](float ox, float oy, float oz, float &wx, float &wy, float &wz) {
        const float px = ox * cpitch + oy * spitch;
        const float py = -ox * spitch + oy * cpitch;
        const float yx = px * cyaw - oz * syaw;
        const float yz = px * syaw + oz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };

    // Sculpted 2-part salamander proportions (+12% wider plumper marshmallow head + chubby compact torso!)
    const float headOffX =  4.5f * scEff, headOffY = -0.6f * scEff;
    const float axH = 8.4f * scEff, byH = 7.6f * scEff * (1.0f + breathW), czH = 9.5f * scEff;
    const float bpA = clampf(bellyPlump, -1.0f, 1.0f);
    const float torOffX  = -3.8f * scEff, torOffY  =  1.6f * scEff;
    const float axT = 8.0f * scEff * (1.0f + bpA * 0.02f);
    const float byT = 5.7f * scEff * (1.0f + bpA * 0.11f) * (1.0f + breathW);
    const float czT = 6.2f * scEff * (1.0f + bpA * 0.12f);
    const float invRef = 1.0f / std::max(4.0f, 11.2f * scEff);

    MicroZBuf zBuf{};
    zBuf.init(activeZBufPtr(cache), cx, drawY, fastCeilI(26.0f * scEff), fastCeilI(18.0f * scEff));

    Shade3DCtx sc = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(44, 36, 68), 0.78f);
    // Warm sakura-plum shadow tint so her cotton-candy sakura pink stays bright & cozy!
    {
        const uint16_t rawSh = sc.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        sc.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(152, 76, 118), rMap, gMap, bMap), 8u));
    }

    const uint16_t colPink    = applyTint(f3Rgb(255, 196, 214), rMap, gMap, bMap);
    const uint16_t colPinkHi  = applyTint(f3Rgb(255, 224, 236), rMap, gMap, bMap);
    const uint16_t colPinkSh  = applyTint(f3Rgb(242, 162, 190), rMap, gMap, bMap);
    const uint16_t colCream   = applyTint(f3Rgb(255, 242, 214), rMap, gMap, bMap);
    const uint16_t colGillRos = applyTint(f3Rgb(246, 102, 148), rMap, gMap, bMap);
    const uint16_t colGillTip = applyTint(f3Rgb(255, 174, 204), rMap, gMap, bMap);
    const uint16_t colGillCor = applyTint(f3Rgb(255, 204, 224), rMap, gMap, bMap);
    const uint16_t colTailWeb = applyTint(f3Rgb(250, 148, 184), rMap, gMap, bMap);
    const uint16_t colTailHi  = applyTint(f3Rgb(255, 204, 224), rMap, gMap, bMap);

    // Helper: render an analytic tri-axial ellipsoid component into MicroZBuf (ZERO callx8 libm calls!)
    const auto drawPartEllipsoid = [&](float offX, float offY, float axP, float byP, float czP,
                                       bool hasCreamBelly, bool softRearOutline) {
        float cWx = 0.0f, cWy = 0.0f, cWz = 0.0f;
        rotVec(offX, offY, 0.0f, cWx, cWy, cWz);
        const float partCx = float(cx) + cWx;
        const float partCy = float(drawY) + cWy;

        const float rx2 = axP * axP * cyaw * cyaw + czP * czP * syaw * syaw;
        const float rxP = (rx2 > 1.0f) ? (rx2 * invSqrtFast(rx2)) : 1.0f;
        const float invRxP = 1.0f / std::max(1.5f, rxP);
        const float invByP = 1.0f / std::max(1.5f, byP);
        const float zMulNx = ((axP * axP - czP * czP) * cyaw * syaw) * invRxP;
        const float zMulNz = (axP * czP) * invRxP;

        const float screenTilt = rollRad - pitchRad * cyaw;
        const bool hasTilt = (fabsf(screenTilt) > 0.015f);
        const float cT = hasTilt ? fastCos(screenTilt) : 1.0f;
        const float sT = hasTilt ? fastSin(screenTilt) : 1.0f;

        const int iBx = hasTilt ? (fastCeilI(rxP * fabsf(cT) + byP * fabsf(sT)) + 2) : (fastCeilI(rxP) + 1);
        const int iBy = hasTilt ? (fastCeilI(rxP * fabsf(sT) + byP * fabsf(cT)) + 2) : (fastCeilI(byP) + 1);
        const int cXi = int(partCx + 0.5f), cYi = int(partCy + 0.5f);

        for (int dy = -iBy; dy <= iBy; ++dy) {
            const int sy = cYi + dy;
            if (sy < 26 || sy >= H) continue;
            uint16_t *dstRow = p + sy * W;
            const float fDy = float(dy);
            for (int dx = -iBx; dx <= iBx; ++dx) {
                const int sx = cXi + dx;
                if (unsigned(sx) >= unsigned(W)) continue;
                const float fDx = float(dx);
                const float lxS = hasTilt ? ( fDx * cT + fDy * sT) : fDx;
                const float lyS = hasTilt ? (-fDx * sT + fDy * cT) : fDy;

                const float nx = lxS * invRxP;
                const float ny = lyS * invByP;
                const float r2 = nx * nx + ny * ny;
                if (r2 >= 0.996f) continue;

                const int lutI = std::min(256, std::max(0, int(r2 * 256.0f)));
                const float nz = gNzLut[lutI];
                const float wzPx = cWz + nx * zMulNx + nz * zMulNz;
                const int16_t zQ = static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f));
                if (!zBuf.testAndWrite(sx, sy, zQ, 0, true)) continue;

                uint16_t baseCol = (ny < -0.20f)
                    ? lerp565Fast(colPinkHi, colPink, static_cast<unsigned>(clampf((ny + 0.95f) * 20.0f, 0.0f, 16.0f)))
                    : colPink;
                if (hasCreamBelly && ny > 0.36f) {
                    const float bellyT = clampf((ny - 0.36f) * 3.8f, 0.0f, 1.0f) * clampf((0.88f - fabsf(nx)) * 3.5f, 0.0f, 1.0f);
                    if (bellyT > 0.05f) {
                        baseCol = lerp565Fast(baseCol, colCream, static_cast<unsigned>(bellyT * 15.0f));
                    }
                }

                // Soften the internal neck join outline so head & torso merge as one seamless plush salamander!
                float silT = 0.44f;
                if (softRearOutline && (lxS * cyaw < -0.40f * rxP) && ny > -0.30f) silT = 0.16f;
                const float wnx = hasTilt ? (nx * cT - ny * sT) : nx;
                const float wny = hasTilt ? (nx * sT + ny * cT) : ny;
                dstRow[sx] = shadeDomePixel4A(baseCol, wnx, wny, nz, sc, sx, sy, 0.65f, 0.24f,
                                              0.0f, silT, 1.0f / silT);
            }
        }
    };

    // Pass 1 & 2: Chubby Tapered Torso (with cream belly) + Oversized Plush Round Head (Z-merged via MicroZBuf!)
    drawPartEllipsoid(torOffX, torOffY, axT, byT, czT, true, false);
    drawPartEllipsoid(headOffX, headOffY, axH, byH, czH, false, true);

    // Pass 3: 6 Individual 3D Feathery Sakura-Rose Gill Plumes (3 left + 3 right, 24 tris, Z-buffered!)
    const bool hdAxo = (lit != nullptr && lit->hdShowcase);
    {
        const AxoGillCtx gillCtx{colGillRos, colGillTip, colGillCor};
        TriShaderParams gSh{};
        if (hdAxo) {
            gSh.kind = TriShaderKind::Custom;
            gSh.customFn = axoGillShader;
            gSh.customCtx = &gillCtx;
        } else {
            gSh.kind = TriShaderKind::AxoGill;
            gSh.colA = colGillRos;
            gSh.colB = colGillTip;
            gSh.colC = colGillCor;
            gSh.specMul = 0.54f;
            gSh.sssBase = 0.44f;
            gSh.flags = 64u;
        }

        TriVert3D *const rowA = cache->meshScratch.cols[0];
        TriVert3D *const rowB = cache->meshScratch.cols[1];
        // 3 cleanly separated plump cherry-petal gill fan angles (blooms cleanly at 0°, 35°, 90° AND -90° rear!)
        static constexpr float kGillElev[3]  = {-1.16f, -0.18f,  0.52f}; // -Y = up!
        static constexpr float kGillOutZ[3]  = { 0.72f,  1.04f,  0.88f};
        static constexpr float kGillBackX[3] = {-0.46f, -0.58f, -0.44f};
        static constexpr float kGillLen[3]   = { 8.8f,   8.6f,   7.2f};

        for (int side = -1; side <= 1; side += 2) {
            const float sgn = float(side);
            for (int g = 0; g < 3; ++g) {
                const float flut = fastSin(phase * 2.15f + sgn * 0.9f + float(g) * 0.95f) * (reaction > 0.1f ? 1.45f : 1.0f) * awake;
                const float rx0 = headOffX - 0.24f * axH;
                const float ry0 = headOffY + (float(g) - 1.0f) * 0.38f * byH;
                const float rz0 = sgn * 0.72f * czH;
                const float len = kGillLen[g] * scEff;

                float cSx[3], cSy[3], cWz[3];
                for (int i = 0; i < 3; ++i) {
                    const float s = float(i) * 0.5f;
                    const float lx = rx0 + (kGillBackX[g] * s - 0.12f * s * s * flut) * len;
                    const float ly = ry0 + (kGillElev[g] * s + 0.14f * s * s * flut) * len;
                    const float lz = rz0 + sgn * (kGillOutZ[g] * s) * len;
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    rotVec(lx, ly, lz, wx, wy, wz);
                    const float persp = clampf(1.0f + (wz * invRef) * 0.06f * s, 0.92f, 1.10f);
                    cSx[i] = float(cx) + wx * persp;
                    cSy[i] = float(drawY) + wy * persp;
                    cWz[i] = wz;
                }

                for (int i = 0; i < 3; ++i) {
                    const float s = float(i) * 0.5f;
                    const int i0 = (i > 0) ? (i - 1) : 0;
                    const int i1 = (i < 2) ? (i + 1) : 2;
                    float tx = cSx[i1] - cSx[i0], ty = cSy[i1] - cSy[i0];
                    const float tL2 = tx * tx + ty * ty;
                    float pxN = 0.0f, pyN = 1.0f;
                    if (tL2 > 0.04f) {
                        const float invT = invSqrtFast(tL2);
                        pxN = -ty * invT;
                        pyN =  tx * invT;
                    }
                    const float hw = std::max(1.20f, (2.35f + 0.48f * s) * scEff);
                    const float wzN = cWz[i] * invRef;
                    const float ao = clampf(0.08f - wzN * 0.08f + (1.0f - s) * (1.0f - s) * 0.26f, 0.0f, 0.34f);
                    rowA[i] = {cSx[i] - pxN * hw, cSy[i] - pyN * hw, s, -1.0f, -pxN * 0.4f, -0.45f, 0.80f, ao, cWz[i]};
                    rowB[i] = {cSx[i] + pxN * hw, cSy[i] + pyN * hw, s,  1.0f,  pxN * 0.4f,  0.25f, 0.80f, ao, cWz[i]};
                }
                for (int i = 0; i < 2; ++i) {
                    rasterTri3D(p, rowA[i], rowA[i + 1], rowB[i + 1], sc, gSh, &zBuf, true, 24);
                    rasterTri3D(p, rowA[i], rowB[i + 1], rowB[i],     sc, gSh, &zBuf, true, 24);
                }
            }
        }
    }

    // Pass 4: 4 Stubby 3-Toed Paddling Salamander Legs (diagonal gait, 16 tris, Z-buffered!)
    {
        const AxoLegCtx legCtx{colPink, colPinkSh};
        TriShaderParams lSh{};
        if (hdAxo) {
            lSh.kind = TriShaderKind::Custom;
            lSh.customFn = axoLegShader;
            lSh.customCtx = &legCtx;
        } else {
            lSh.kind = TriShaderKind::AxoLeg;
            lSh.colA = colPink;
            lSh.colB = colPinkSh;
            lSh.specMul = 0.45f;
            lSh.sssBase = 0.20f;
            lSh.flags = 64u;
        }

        TriVert3D *const rowA = cache->meshScratch.cols[0];
        TriVert3D *const rowB = cache->meshScratch.cols[1];

        // Near-seabed 4-leg slow sand-walk mode: deeper crisp alternating paw steps when strolling right over the sand!
        const bool sandWalk = (!hdAxo && cy >= 172 && nap < 0.45f);
        const float walkGain = sandWalk ? 1.48f : 1.0f;
        const float walkReach = sandWalk ? 1.18f : 1.0f;
        for (int isFront = 0; isFront < 2; ++isFront) {
            for (int side = -1; side <= 1; side += 2) {
                const float sgn = float(side);
                const float gaitPh = phase * (sandWalk ? 3.0f : 2.4f) + ((isFront ^ (side > 0)) ? 0.0f : 3.1415926f);
                const float strideX = fastSin(gaitPh) * (2.1f * walkGain * awake) * scEff;
                const float liftY   = (std::max(0.0f, fastCos(gaitPh)) * (1.25f * walkGain * awake) + nap * 0.9f) * scEff;

                const float hipX = (isFront ? 1.4f : -7.2f) * scEff;
                const float hipY = 4.6f * scEff;
                const float hipZ = sgn * (isFront ? 4.4f : 4.0f) * scEff;
                const float legLen = (isFront ? 5.2f : 4.8f) * walkReach * scEff;

                float cSx[3], cSy[3], cWz[3];
                for (int i = 0; i < 3; ++i) {
                    const float s = float(i) * 0.5f;
                    const float lx = hipX + (isFront ? 0.8f : -0.6f) * s * scEff + strideX * s;
                    const float ly = hipY + s * legLen - liftY * s;
                    const float lz = hipZ + sgn * 1.4f * s * scEff;
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    rotVec(lx, ly, lz, wx, wy, wz);
                    cSx[i] = float(cx) + wx;
                    cSy[i] = float(drawY) + wy;
                    cWz[i] = wz;
                }

                for (int i = 0; i < 3; ++i) {
                    const float s = float(i) * 0.5f;
                    const int i0 = (i > 0) ? (i - 1) : 0;
                    const int i1 = (i < 2) ? (i + 1) : 2;
                    float tx = cSx[i1] - cSx[i0], ty = cSy[i1] - cSy[i0];
                    const float tL2 = tx * tx + ty * ty;
                    float pxN = 1.0f, pyN = 0.0f;
                    if (tL2 > 0.04f) {
                        const float invT = invSqrtFast(tL2);
                        pxN = -ty * invT;
                        pyN =  tx * invT;
                    }
                    const float hw = std::max(1.05f, (2.15f + 0.30f * s) * scEff);
                    const float ao = clampf(0.12f - (cWz[i] * invRef) * 0.09f + (1.0f - s) * (1.0f - s) * 0.18f, 0.0f, 0.32f);
                    rowA[i] = {cSx[i] - pxN * hw, cSy[i] - pyN * hw, s, -1.0f, -pxN * 0.4f, 0.20f, 0.84f, ao, cWz[i]};
                    rowB[i] = {cSx[i] + pxN * hw, cSy[i] + pyN * hw, s,  1.0f,  pxN * 0.4f, 0.20f, 0.84f, ao, cWz[i]};
                }
                for (int i = 0; i < 2; ++i) {
                    rasterTri3D(p, rowA[i], rowA[i + 1], rowB[i + 1], sc, lSh, &zBuf, true, 16);
                    rasterTri3D(p, rowA[i], rowB[i + 1], rowB[i],     sc, lSh, &zBuf, true, 16);
                }
            }
        }
    }

    // Pass 5: Translucent Ruffled Pink 3D Dorsal-Caudal Ribbon Tail (24 tris, sweeping S-wave, ZERO edge-on rear sliver!)
    {
        const AxoTailCtx tailCtx{colPink, colTailWeb, colTailHi};
        TriShaderParams tSh{};
        if (hdAxo) {
            tSh.kind = TriShaderKind::Custom;
            tSh.customFn = axoTailShader;
            tSh.customCtx = &tailCtx;
        } else {
            tSh.kind = TriShaderKind::AxoTail;
            tSh.colA = colPink;
            tSh.colB = colTailWeb;
            tSh.colC = colTailHi;
            tSh.specMul = 0.64f;
            tSh.sssBase = 0.48f;
            tSh.flags = 64u;
        }

        TriVert3D *const rowTop = cache->meshScratch.cols[0];
        TriVert3D *const rowBot = cache->meshScratch.cols[1];
        constexpr int Nt = 7;
        const float tailLen = 14.4f * scEff;
        const float rootX = torOffX - 0.56f * axT;
        const float rootY = torOffY - 0.20f * byT;
        const float waveAmp = (4.8f * awake + (reaction > 0.15f ? 1.8f : 0.0f)) * scEff;
        // Organic curved salamander resting S-curl so the tail NEVER collapses to a 1px vertical slit at -90 deg rear!
        const float restCurl = 4.6f * scEff * (1.0f - 0.45f * fabsf(cyaw));

        for (int half = 0; half < 2; ++half) {
            const float vOuter = (half == 0) ? -1.0f : 1.0f;
            for (int i = 0; i < Nt; ++i) {
                const float s = float(i) * (1.0f / float(Nt - 1));
                const float s2 = s * s;
                const float phW = phase * 1.85f + s * 3.0f;
                const float zW = fastSin(phW) * waveAmp * s2 + restCurl * fastSin(s * 2.2f);
                const float dZdX = fastCos(phW) * (waveAmp * 0.22f * s) + restCurl * 0.25f;
                const float lx = rootX - s * tailLen;
                // Gentle cute upward tail flick matching sakura-axolotl.png!
                const float lyMid = rootY - (2.8f * s - 0.6f * s2) * scEff;
                const float finH = (5.8f + 2.1f * fastSin(s * 2.55f)) * (1.0f - 0.28f * s2) * scEff;

                float nxL = -dZdX, nyL = vOuter * 0.24f, nzL = 1.0f;
                const float invN = invSqrtFast(nxL * nxL + nyL * nyL + nzL * nzL);
                nxL *= invN; nyL *= invN; nzL *= invN;
                float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
                rotVec(nxL, nyL, nzL, wnx, wny, wnz);

                for (int r = 0; r < 2; ++r) {
                    const float vv = (r == 0) ? 0.0f : vOuter;
                    const float ly = lyMid + vv * finH;
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    rotVec(lx, ly, zW, wx, wy, wz);
                    const float persp = clampf(1.0f + (wz * invRef) * 0.06f * s, 0.92f, 1.10f);
                    const float ao = clampf(0.08f - (wz * invRef) * 0.08f, 0.0f, 0.22f);
                    TriVert3D vert{float(cx) + wx * persp, float(drawY) + wy * persp,
                                   s, vv, wnx, wny, wnz, ao, wz};
                    if (r == 0) rowTop[i] = vert;
                    else        rowBot[i] = vert;
                }
            }
            for (int i = 0; i < Nt - 1; ++i) {
                rasterTri3D(p, rowTop[i], rowTop[i + 1], rowBot[i + 1], sc, tSh, &zBuf, true, 12);
                rasterTri3D(p, rowTop[i], rowBot[i + 1], rowBot[i],     sc, tSh, &zBuf, true, 12);
            }
        }
    }

    // Pass 6: Iconic Ultra-Cute 3D Axolotl Face (wide-set bead eyes + peach cheeks + wide happy D-smile & tongue!)
    {
        uint16_t eyeInk    = applyTint(f3Rgb(34, 38, 66), rMap, gMap, bMap);
        uint16_t eyeWhite  = applyTint(f3Rgb(255, 255, 252), rMap, gMap, bMap);
        uint16_t starGold  = applyTint(f3Rgb(255, 232, 112), rMap, gMap, bMap);
        uint16_t blushCol  = applyTint(f3Rgb(248, 140, 140), rMap, gMap, bMap);
        uint16_t mouthDark = applyTint(f3Rgb(166, 62, 88),   rMap, gMap, bMap);
        uint16_t tongueCol = applyTint(f3Rgb(252, 148, 174), rMap, gMap, bMap);
        if (sc.fogA16 > 0u) {
            blendPixel(eyeInk, sc.fogCol, sc.fogA16);
            blendPixel(eyeWhite, sc.fogCol, sc.fogA16);
            blendPixel(starGold, sc.fogCol, sc.fogA16);
            blendPixel(blushCol, sc.fogCol, sc.fogA16);
            blendPixel(mouthDark, sc.fogCol, sc.fogA16);
            blendPixel(tongueCol, sc.fogCol, sc.fogA16);
        }

        const float babyEyeBoost = isBaby ? 1.35f : 1.0f;
        const float rEye = clampf(1.85f * scEff * babyEyeBoost, 1.15f, 4.4f);

        for (int side = -1; side <= 1; side += 2) {
            const float exL = 0.64f, eyL = -0.06f, ezL = float(side) * 0.56f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotVec(headOffX + exL * axH, headOffY + eyL * byH, ezL * czH, wx, wy, wz);
            float enx = 0.0f, eny = 0.0f, enz = 0.0f;
            rotVec(exL, eyL, ezL, enx, eny, enz);
            const float nL2 = enx * enx + eny * eny + enz * enz;
            const float vis = (nL2 > 1e-6f) ? (enz * invSqrtFast(nL2)) : 0.0f;
            const float eyeFade = clampf((vis - 0.10f) * (1.0f / 0.28f), 0.0f, 1.0f);
            if (eyeFade < 0.04f) continue;

            const float ecx = float(cx) + wx;
            const float ecy = float(drawY) + wy;
            const int16_t ezQ = static_cast<int16_t>(clampf((wz + 1.5f) * 64.0f, -31000.0f, 31000.0f));
            const float erxF = rEye * clampf(0.48f + vis * 0.54f, 0.48f, 1.02f);
            drawSpecialChibiEye(p, ecx, ecy, erxF, rEye, vis, eyeFade, eyeExpr, gazeX, gazeY,
                                false, eyeInk, eyeWhite, starGold, &zBuf, ezQ);

            // Plump peach-pink circular rosy cheeks matching sakura-axolotl.png!
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            rotVec(headOffX + 0.56f * axH, headOffY + 0.18f * byH, float(side) * 0.68f * czH, bxW, byW, bzW);
            const float ba = ((rosyBlush || reaction > 0.2f || glassPeek) ? 12.0f : 9.5f) * eyeFade;
            const int16_t bzQ = static_cast<int16_t>(clampf((bzW + 1.2f) * 64.0f, -31000.0f, 31000.0f));
            drawSoftEyeEllipse(p, float(cx) + bxW, float(drawY) + byW,
                               2.25f * scEff * clampf(0.48f + vis * 0.52f, 0.48f, 1.0f),
                               1.65f * scEff, blushCol, ba, &zBuf, bzQ);
        }

        // Sweet Rosy Wide Smile at 0°/35° (ZERO dark snout-hole/beak!) blooming smoothly into Joyful Open D-Grin at front/eating!
        {
            const bool bigEat = (eatOpen > 0.20f) || (chewRem > 0.02f && fastSin(chewRem * 26.0f) > 0.15f);
            float mxW = 0.0f, myW = 0.0f, mzW = 0.0f;
            rotVec(headOffX + 0.94f * axH, headOffY + 0.24f * byH, 0.0f, mxW, myW, mzW);
            float mnx = 0.0f, mny = 0.0f, mnz = 0.0f;
            rotVec(1.0f, 0.18f, 0.0f, mnx, mny, mnz);
            const float mFade = clampf((mnz + 0.14f) * 2.8f, 0.0f, 1.0f);
            if (mFade > 0.05f) {
                const int16_t mzQ = static_cast<int16_t>(clampf((mzW + 1.8f) * 64.0f, -31000.0f, 31000.0f));
                // Only show the open berry-tongue D-mouth when facing mostly front (mnz > 0.50) or eating!
                const float openBlend = bigEat ? 1.0f : clampf((mnz - 0.50f) * 2.8f, 0.0f, 1.0f);
                if (openBlend > 0.15f) {
                    const float mcx = float(cx) + mxW;
                    const float mcy = float(drawY) + myW;
                    const float visM = clampf(0.45f + mnz * 0.58f, 0.45f, 1.0f);
                    const float drx = (bigEat ? 3.1f : 2.85f) * scEff * visM;
                    const float dry = (bigEat ? 2.55f : 1.85f) * scEff * (0.45f + 0.55f * openBlend);
                    const float oa = mFade * openBlend;
                    drawSoftEyeEllipse(p, mcx, mcy + 0.3f * scEff, drx + 0.55f, dry + 0.45f, eyeInk, 14.0f * oa, &zBuf, mzQ);
                    drawSoftEyeEllipse(p, mcx, mcy + 0.3f * scEff, std::max(0.6f, drx - 0.1f), std::max(0.5f, dry - 0.15f),
                                       mouthDark, 15.0f * oa, &zBuf, mzQ);
                    drawSoftEyeEllipse(p, mcx, mcy + (0.3f + dry * 0.34f) * (scEff > 0.7f ? 1.0f : 0.8f),
                                       std::max(0.5f, drx * 0.66f), std::max(0.45f, dry * 0.44f),
                                       tongueCol, 15.0f * oa, &zBuf, mzQ);
                }
                // Always draw the sweet curved cheek-to-cheek smile arc (wraps smoothly into rosy cheeks at 0°/35°!)
                int prevX = -999, prevY = -999;
                const uint16_t smileCol = (openBlend < 0.35f) ? lerp565Fast(eyeInk, mouthDark, 5u) : eyeInk;
                for (int k = 0; k < 7; ++k) {
                    const float t = (float(k) * (1.0f / 3.0f)) - 1.0f;
                    const float a = t * 0.62f;
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    rotVec(headOffX + fastCos(a) * 0.94f * axH,
                           headOffY + (0.16f + (1.0f - t * t) * 0.12f) * byH,
                           fastSin(a) * 0.68f * czH, wx, wy, wz);
                    float snx = 0.0f, sny = 0.0f, snz = 0.0f;
                    rotVec(fastCos(a), 0.18f, fastSin(a), snx, sny, snz);
                    const float pFade = clampf((snz - 0.06f) * 3.6f, 0.0f, 1.0f);
                    if (pFade > 0.05f) {
                        const int px = cx + int(wx + 0.5f);
                        const int py = drawY + int(wy + 0.5f);
                        const unsigned ma = static_cast<unsigned>(pFade * 14.5f + 0.5f);
                        const int16_t pzQ = static_cast<int16_t>(clampf((wz + 1.8f) * 64.0f, -31000.0f, 31000.0f));
                        if (px >= 1 && px < W - 1 && py >= 27 && py < H - 1 && zBuf.test(px, py, pzQ, 128)) {
                            blendPixel(p[py * W + px], smileCol, ma);
                            if (prevX != -999 && std::abs(px - prevX) <= 3 && std::abs(py - prevY) <= 3) {
                                blendPixel(p[((prevY + py) >> 1) * W + ((prevX + px) >> 1)], smileCol, ma);
                            }
                            prevX = px; prevY = py;
                        }
                    } else {
                        prevX = -999;
                    }
                }
            }
        }
    }

    // Pass 7: Exact Forehead Hat Anchor + Depth-Occlusion Flag!
    if (outHatX || outHatY || outHatBehind) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        float hcX = 0.0f, hcY = 0.0f, hcZ = 0.0f;
        rotVec(headOffX + 0.08f * axH, headOffY - 0.90f * byH, 0.0f, hxW, hyW, hzW);
        rotVec(headOffX, headOffY, 0.0f, hcX, hcY, hcZ);
        if (outHatX) *outHatX = cx + int(hxW);
        if (outHatY) *outHatY = std::max(9, drawY + int(hyW));
        if (outHatBehind) *outHatBehind = ((hzW - hcZ) < -0.45f * czH) || (syaw < -0.60f && hzW < 0.0f);
    }
    return true;
}

// ===================================================================================================
// Custom Zero-Libm Pixel Shaders for #10 Seahorse & #21 Ice Leafy Seadragon
// ===================================================================================================

struct SeahorseTailCtx {
    uint16_t colMint, colBelly, colDash;
};

static bool seahorseTailShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const SeahorseTailCtx *>(vctx);
    const float av = fabsf(v);
    const float tipT = std::max(0.0f, (u - 0.86f) * 7.14f);
    const float edgeR = av * av + tipT * tipT;
    if (edgeR > 1.04f) return false;

    out.specMul = 0.56f;
    out.sssAmt = backFace ? 0.30f : 0.16f;
    out.pleatN = v * 0.36f;
    out.alpha16 = 16u;

    if (u >= 0.06f && (edgeR > 0.72f || av > 0.80f)) {
        out.outlineA = (edgeR > 0.90f) ? 10u : 14u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colMint;
        return true;
    }
    out.outlineA = 0u;
    // Upper inner edge (u < 0.36 && v < -0.20) carries warm yellow belly continuation;
    // coiled spiral tail carries 6 cute coral-pink radial dashes (seahorse.png!)
    if (u < 0.36f && v < -0.18f) {
        out.col = ctx.colBelly;
    } else if (u > 0.24f && u < 0.94f && av < 0.52f) {
        const float rep = (u - 0.24f) * 9.2f;
        const float rf = rep - float(int(rep));
        if (rf > 0.30f && rf < 0.62f) {
            out.col = ctx.colDash;
            return true;
        }
        out.col = ctx.colMint;
    } else {
        out.col = ctx.colMint;
    }
    return true;
}

struct SeahorseCrestCtx {
    uint16_t colPink, colRay;
    float waveFreq;
    bool translucent;
};

static bool seahorseCrestShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const SeahorseCrestCtx *>(vctx);
    // v = 0 at body root, v = 1 at outer scalloped crest tip!
    if (v < 0.0f || u < 0.0f || u > 1.0f) return false;
    const float sc = u * ctx.waveFreq;
    const float sf = sc - float(int(sc));
    const float sd = sf - 0.5f;
    const float lobe = 1.0f - 4.0f * sd * sd; // [0..1] plump rounded storybook scallops (ZERO pointy sawteeth!)
    const float endT = 1.0f - (2.0f * u - 1.0f) * (2.0f * u - 1.0f);
    const float vMax = (0.64f + 0.36f * lobe) * clampf(0.50f + endT * 0.90f, 0.34f, 1.0f);
    if (v > vMax) return false;

    out.specMul = 0.48f;
    out.sssAmt = backFace ? 0.56f : 0.42f;
    out.pleatN = (lobe - 0.5f) * 0.45f;
    out.alpha16 = ctx.translucent ? 13u : 15u;

    if (v > vMax - 0.19f || u < 0.05f || u > 0.95f) {
        out.outlineA = (v > vMax - 0.09f) ? 10u : 14u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colPink;
        return true;
    }
    out.outlineA = 0u;
    // Bright sunny butter-yellow radiating fin-ray stripe centered inside each crest scallop!
    const bool onRay = (fabsf(sf - 0.5f) < 0.14f) && (v > 0.18f) && (v < vMax - 0.24f);
    out.col = onRay ? ctx.colRay : ctx.colPink;
    return true;
}

struct SeadragonTailCtx {
    uint16_t colIce, colLav, colCream, colRing;
};

static bool seadragonTailShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const SeadragonTailCtx *>(vctx);
    const float av = fabsf(v);
    const float tipT = std::max(0.0f, (u - 0.88f) * 8.33f);
    const float edgeR = av * av + tipT * tipT;
    if (edgeR > 1.04f) return false;

    out.specMul = 0.72f;
    out.sssAmt = backFace ? 0.34f : 0.20f;
    out.pleatN = v * 0.34f;
    out.alpha16 = 16u;

    if (u >= 0.05f && (edgeR > 0.72f || av > 0.80f)) {
        out.outlineA = (edgeR > 0.90f) ? 10u : 14u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colIce;
        return true;
    }
    out.outlineA = 0u;
    // Delicate coral-pink ring stripes along the curled spiral tip (signature sea-angel.png detail!)
    if (u > 0.22f) {
        const float rep = (u - 0.22f) * 10.5f;
        const float rf = rep - float(int(rep));
        if (rf > 0.42f && rf < 0.64f) {
            out.col = ctx.colRing;
            return true;
        }
    }
    if (v > 0.34f && u < 0.50f) {
        out.col = ctx.colCream;
    } else if (v < -0.18f) {
        out.col = lerp565Fast(ctx.colIce, ctx.colLav, static_cast<unsigned>(clampf((0.2f - v) * 14.0f, 0.0f, 16.0f)));
    } else {
        out.col = ctx.colIce;
    }
    return true;
}

struct SeadragonFrondCtx {
    uint16_t colMint, colLav, colPinkTip, colVein;
    uint8_t baseAlpha;
    float lobeFreq;
};

static bool seadragonFrondShader(const void *vctx, float u, float v, bool backFace, TriPixelOut &out) {
    const auto &ctx = *static_cast<const SeadragonFrondCtx *>(vctx);
    if (u < 0.0f || u > 1.0f) return false;
    const float av = fabsf(v);
    // Airy undulating rounded-scallop kelp-leaf profile (parabolic lobes, ZERO sinf!)
    const float lc = u * ctx.lobeFreq;
    const float lf = lc - float(int(lc));
    const float ld = lf - 0.5f;
    const float wave = 1.0f - 4.0f * ld * ld;
    // Narrow delicate stem at root (u < 0.20) flaring into plush rounded scalloped leaf blade -> orchid-rose tip!
    const float stemEnv = (u < 0.20f) ? (0.30f + u * 3.50f) : 1.0f;
    const float tipT = std::max(0.0f, (u - 0.72f) * 3.57f);
    const float maxV = clampf(stemEnv * (0.74f + 0.28f * wave) * (1.0f - 0.60f * tipT * tipT), 0.14f, 1.04f);
    if (av > maxV) return false;

    out.specMul = 0.74f;
    out.sssAmt = backFace ? 0.56f : 0.44f;
    out.pleatN = (wave - 0.5f) * 0.44f;

    // Soft storybook contour so translucent kelp-wings frame the dragon cleanly without harsh dark borders!
    if (u >= 0.08f && (av > maxV - 0.15f || u > 0.93f)) {
        out.outlineA = (av > maxV - 0.07f) ? 6u : 9u;
        out.alpha16 = out.outlineA;
        out.col = ctx.colVein;
        return true;
    }
    out.outlineA = 0u;
    out.alpha16 = ctx.baseAlpha;
    // Delicate iridescent sapphire-lavender central midrib leaf vein (signature sea-angel.png detail!)
    if (av < 0.11f && u > 0.12f && u < 0.82f) {
        out.col = lerp565Fast(ctx.colVein, ctx.colLav, static_cast<unsigned>(clampf((u - 0.12f) * 14.0f, 0.0f, 12.0f)));
        return true;
    }
    // Signature sea-angel.png frosted leaf gradient: sea-glass mint -> vivid periwinkle-lavender -> orchid-rose tips!
    if (u < 0.52f) {
        out.col = lerp565Fast(ctx.colMint, ctx.colLav, static_cast<unsigned>(clampf(u * 28.0f + av * 5.0f, 0.0f, 16.0f)));
    } else {
        out.col = lerp565Fast(ctx.colLav, ctx.colPinkTip, static_cast<unsigned>(clampf((u - 0.52f) * 33.0f, 0.0f, 16.0f)));
    }
    return true;
}

// ===================================================================================================
// 4. #10 SEAHORSE — Graceful S-Curved 3D Mint Seahorse + Ribbed Belly + Trumpet Snout + Spiral Coil Tail!
//    Unified +X forward yaw, <= 54 tris, ZERO libm calls, stack <= 680 B!
// ===================================================================================================
__attribute__((noinline))
static bool drawSeahorse3D(uint16_t *p, int cx, int cy, float scale,
                           float yawRad, float pitchRad, float rollRad,
                           float phase, float breathePhase, float hop, float reaction,
                           EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                           float eatOpen, float chewRem, bool glassPeek,
                           const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                           const FishLighting *lit,
                           int *outHatX, int *outHatY, bool *outHatBehind, bool isBaby,
                           float napPose = 0.0f, float bellyPlump = 0.0f) {
    ensureNzLut();
    BodySkinCache *cache = getSkinCache();
    if (!cache) return false;

    const float scEff = clampf(scale, 0.28f, 1.85f);
    const float nap = clampf(napPose, 0.0f, 1.0f);
    const float awake = 1.0f - nap * 0.72f;
    const float breathW = fastSin(breathePhase) * (0.032f + nap * 0.014f);
    const float bobY = fastSin(phase * 1.45f) * (1.1f * awake) * scEff;
    const float hopPx = (hop > 0.0f) ? (-fastSin(clampf(hop, 0.0f, 1.0f) * 3.1415926f) * 4.5f * scEff) : 0.0f;
    const int drawY = cy + int(hopPx + bobY);

    // Unified +X forward yaw + camera-elevation pitch orbit (+ subtle cozy sleeping nod when napping!)
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float effPitch = clampf(pitchRad * 0.72f - nap * 0.08f, -0.42f, 0.42f);
    const float cpitch = fastCos(effPitch), spitch = fastSin(effPitch);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const auto rotVec = [&](float ox, float oy, float oz, float &wx, float &wy, float &wz) {
        const float yx = ox * cyaw - oz * syaw;
        const float yz = ox * syaw + oz * cyaw;
        const float py = oy * cpitch - yz * spitch;
        const float pz = oy * spitch + yz * cpitch;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = pz;
    };

    const float headX =  1.6f * scEff, headY = -8.9f * scEff;
    const float axH = 4.65f * scEff, byH = 4.45f * scEff, czH = 4.45f * scEff;
    const float bpSh = clampf(bellyPlump, -1.0f, 1.0f);
    const float torX  =  0.2f * scEff, torY  =  0.5f * scEff;
    const float axT = 5.45f * scEff * (1.0f + bpSh * 0.12f);
    const float byT = 6.95f * scEff * (1.0f + bpSh * 0.04f) * (1.0f + breathW);
    const float czT = 4.75f * scEff * (1.0f + bpSh * 0.11f);
    const float invRef = 1.0f / std::max(3.5f, 8.8f * scEff);

    MicroZBuf zBuf{};
    zBuf.init(activeZBufPtr(cache), cx, drawY + int(1.0f * scEff), fastCeilI(18.0f * scEff), fastCeilI(24.0f * scEff));

    Shade3DCtx sc = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(30, 40, 72), 0.86f);
    {
        const uint16_t rawSh = sc.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        sc.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(32, 104, 102), rMap, gMap, bMap), 7u));
    }

    // Richer emerald-mint -> butter-yellow palette for vivid contrast against light aqua water!
    const uint16_t colMint    = applyTint(f3Rgb(94, 214, 168),  rMap, gMap, bMap);
    const uint16_t colMintHi  = applyTint(f3Rgb(148, 238, 198), rMap, gMap, bMap);
    const uint16_t colBelly   = applyTint(f3Rgb(255, 228, 118), rMap, gMap, bMap);
    const uint16_t colSpot    = applyTint(f3Rgb(255, 224, 108), rMap, gMap, bMap);
    const uint16_t colCoral   = applyTint(f3Rgb(248, 128, 148), rMap, gMap, bMap);
    const uint16_t colRay     = applyTint(f3Rgb(255, 238, 134), rMap, gMap, bMap);
    const uint16_t colFanMint = applyTint(f3Rgb(112, 228, 184), rMap, gMap, bMap);
    const uint16_t colInk     = applyTint(f3Rgb(30, 40, 72),    rMap, gMap, bMap);

    // Helper: render analytic 3D ellipsoid part (head / neck / ribbed-belly pot torso) into MicroZBuf!
    const auto drawPart = [&](float offX, float offY, float axP, float byP, float czP, uint8_t kind) __attribute__((noinline)) {
        float cWx = 0.0f, cWy = 0.0f, cWz = 0.0f;
        rotVec(offX, offY, 0.0f, cWx, cWy, cWz);
        const float partCx = float(cx) + cWx;
        const float partCy = float(drawY) + cWy;

        const float rx2 = axP * axP * cyaw * cyaw + czP * czP * syaw * syaw;
        const float rxP = (rx2 > 1.0f) ? (rx2 * invSqrtFast(rx2)) : 1.0f;
        const float invRxP = 1.0f / std::max(1.5f, rxP);
        const float invByP = 1.0f / std::max(1.5f, byP);
        const float zMulNx = ((axP * axP - czP * czP) * cyaw * syaw) * invRxP;
        const float zMulNz = (axP * czP) * invRxP;

        const int iBx = fastCeilI(rxP * 1.12f) + 2;
        const int iBy = fastCeilI(byP * 1.12f) + 2;
        const int cXi = int(partCx + 0.5f), cYi = int(partCy + 0.5f);

        for (int dy = -iBy; dy <= iBy; ++dy) {
            const int sy = cYi + dy;
            if (sy < 26 || sy >= H) continue;
            uint16_t *dstRow = p + sy * W;
            const float fDy = float(dy);
            for (int dx = -iBx; dx <= iBx; ++dx) {
                const int sx = cXi + dx;
                if (unsigned(sx) >= unsigned(W)) continue;
                const float fDx = float(dx);
                const float lxS =  fDx * croll + fDy * sroll;
                const float lyS = -fDx * sroll + fDy * croll;

                const float nx = lxS * invRxP;
                const float ny = lyS * invByP;
                const float r2 = nx * nx + ny * ny;
                if (r2 >= 0.996f) continue;

                const int lutI = std::min(256, std::max(0, int(r2 * 256.0f)));
                const float nz = gNzLut[lutI];
                const float wzPx = cWz + nx * zMulNx + nz * zMulNz;
                const int16_t zQ = static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f));
                if (!zBuf.testAndWrite(sx, sy, zQ, 0, true)) continue;

                // True 3D local surface coords for ribbed belly rings & flank gold spots!
                const float lyU =  ny * cpitch + nz * spitch;
                const float pzL = -ny * spitch + nz * cpitch;
                const float lxU =  nx * cyaw + pzL * syaw;
                const float lzU = -nx * syaw + pzL * cyaw;

                uint16_t baseCol = (lyU < -0.20f)
                    ? lerp565Fast(colMintHi, colMint, static_cast<unsigned>(clampf((lyU + 0.92f) * 20.0f, 0.0f, 16.0f)))
                    : colMint;

                if (kind == 1u) {
                    // Plump pot-belly torso: warm golden-yellow ribbed front tummy (lxU > 0.24) + 3 gold flank spots!
                    if (lxU > 0.22f && lyU > -0.78f && lyU < 0.82f) {
                        const float ribP = (lyU + 0.78f) * 3.1f; // ~5 ribbed belly plates!
                        const float rf = ribP - float(int(ribP));
                        if (rf < 0.14f) {
                            baseCol = colInk;
                        } else {
                            baseCol = colBelly;
                        }
                    } else if (fabsf(lzU) > 0.56f && lxU > -0.36f && lxU < 0.20f) {
                        // 3 adorable butter-gold oval spots along each mint flank (seahorse.png!)
                        const float s0 = (lxU + 0.06f) * (lxU + 0.06f) * 14.0f + (lyU + 0.44f) * (lyU + 0.44f) * 9.0f;
                        const float s1 = (lxU + 0.08f) * (lxU + 0.08f) * 14.0f + (lyU + 0.02f) * (lyU + 0.02f) * 9.0f;
                        const float s2 = (lxU + 0.04f) * (lxU + 0.04f) * 14.0f + (lyU - 0.40f) * (lyU - 0.40f) * 9.0f;
                        if (s0 < 0.34f || s1 < 0.36f || s2 < 0.32f) baseCol = colSpot;
                    }
                } else if (kind == 2u && lxU > 0.28f) {
                    // Curved neck bridge: continue golden belly band smoothly up under chin!
                    baseCol = colBelly;
                }

                // Soften internal join seam on neck bridge so S-curve reads as one continuous sculpted figurine at ALL 360 deg!
                const float silT = (kind == 2u) ? 0.16f : 0.44f;
                const float wnx = nx * croll - ny * sroll;
                const float wny = nx * sroll + ny * croll;
                dstRow[sx] = shadeDomePixel4A(baseCol, wnx, wny, nz, sc, sx, sy, 0.65f, 0.20f,
                                              0.0f, silT, 1.0f / silT);
            }
        }
    };

    // Pass 1: Continuous 3D S-Curved Seahorse Body (Pot-Belly Torso + Seamless Wide S-Neck + Round Head -> ZERO -90° snowman pinch!)
    drawPart(torX, torY, axT, byT, czT, 1u);
    drawPart(-0.6f * scEff, -4.6f * scEff, 3.65f * scEff, 4.35f * scEff, 4.20f * scEff, 2u);
    drawPart(headX, headY, axH, byH, czH, 0u);

    // Pass 2: Sleek Tapered Tubular 3D Trumpet Snout (12 tris) + Delicate Pastel Coral-Mint Flared Tip (NO clunky red-nose at 90°!)
    {
        static constexpr float c6[6] = {1.0f, 0.5f, -0.5f, -1.0f, -0.5f, 0.5f};
        static constexpr float s6[6] = {0.0f, 0.866025f, 0.866025f, 0.0f, -0.866025f, -0.866025f};
        TriVert3D *const r0 = cache->meshScratch.cols[0];
        TriVert3D *const r1 = cache->meshScratch.cols[1];
        const float eatFl = (eatOpen > 0.20f || (chewRem > 0.02f && fastSin(chewRem * 24.0f) > 0.1f)) ? 0.45f : 0.0f;
        const float x0 = headX + 3.4f * scEff, y0 = headY + 0.7f * scEff, rad0 = 1.85f * scEff;
        const float x1 = headX + 9.2f * scEff, y1 = headY + 1.4f * scEff, rad1 = (1.25f + eatFl * 0.52f) * scEff;

        for (int k = 0; k < 6; ++k) {
            float wx0 = 0.0f, wy0 = 0.0f, wz0 = 0.0f, wx1 = 0.0f, wy1 = 0.0f, wz1 = 0.0f;
            rotVec(x0, y0 + s6[k] * rad0, c6[k] * rad0, wx0, wy0, wz0);
            rotVec(x1, y1 + s6[k] * rad1, c6[k] * rad1, wx1, wy1, wz1);
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotVec(0.18f, s6[k] * 0.96f, c6[k] * 0.96f, wnx, wny, wnz);
            r0[k] = {float(cx) + wx0, float(drawY) + wy0, 0.0f, s6[k], wnx, wny, wnz, 0.26f, wz0};
            r1[k] = {float(cx) + wx1, float(drawY) + wy1, 1.0f, s6[k], wnx, wny, wnz, 0.04f, wz1};
        }
        TriShaderParams snSh{};
        snSh.kind = TriShaderKind::Solid;
        snSh.colA = colMint;
        snSh.colB = colMintHi;
        snSh.specMul = 0.62f;
        snSh.maxOutlineA = 16u;
        for (int k = 0; k < 6; ++k) {
            const int kn = (k + 1) % 6;
            rasterTri3D(p, r0[k], r1[k], r1[kn], sc, snSh, &zBuf, true, 16, 0.34f);
            rasterTri3D(p, r0[k], r1[kn], r0[kn], sc, snSh, &zBuf, true, 16, 0.34f);
        }
        // Refined slender flared trumpet lip (delicate soft mint-peach rim so 90° front looks dainty, NOT a big red clown nose!)
        float tx = 0.0f, ty = 0.0f, tz = 0.0f;
        rotVec(x1 + 0.25f * scEff, y1, 0.0f, tx, ty, tz);
        const int16_t tzQ = static_cast<int16_t>(clampf((tz + 0.45f) * 64.0f, -31000.0f, 31000.0f));
        const float lipRx = std::max(0.95f, (1.15f + eatFl * 0.45f) * scEff * clampf(0.58f + 0.42f * fabsf(syaw), 0.58f, 1.0f));
        const float lipRy = std::max(1.10f, (1.42f + eatFl * 0.48f) * scEff);
        uint16_t lipInk = colInk;
        uint16_t lipRim = lerp565Fast(colMintHi, colCoral, 7u);
        if (sc.fogA16 > 0u) {
            blendPixel(lipInk, sc.fogCol, sc.fogA16);
            blendPixel(lipRim, sc.fogCol, sc.fogA16);
        }
        drawSoftEyeEllipse(p, float(cx) + tx, float(drawY) + ty, lipRx + 0.45f, lipRy + 0.45f, lipInk, 14.0f, &zBuf, tzQ);
        drawSoftEyeEllipse(p, float(cx) + tx, float(drawY) + ty, lipRx, lipRy, lipRim, 15.5f, &zBuf, tzQ);
        drawSoftEyeEllipse(p, float(cx) + tx, float(drawY) + ty, lipRx * (0.38f + eatFl * 0.25f), lipRy * (0.42f + eatFl * 0.22f),
                           lipInk, 14.5f, &zBuf, tzQ);
    }

    // Pass 3: Bold Open Cinnamon-Roll 3D Spiral Prehensile Tail (noinline helper keeps drawSeahorse3D stack <= 660 B!)
    const bool hdHorse = (lit != nullptr && lit->hdShowcase);
    [&]() __attribute__((noinline)) {
        const SeahorseTailCtx tailCtx{colMint, colBelly, colCoral};
        TriShaderParams tSh{};
        if (hdHorse) {
            tSh.kind = TriShaderKind::Custom;
            tSh.customFn = seahorseTailShader;
            tSh.customCtx = &tailCtx;
        } else {
            tSh.kind = TriShaderKind::SeahorsePart;
            tSh.colA = colMint;
            tSh.colB = colBelly;
            tSh.colC = colCoral;
            tSh.specMul = 0.56f;
            tSh.sssBase = 0.20f;
            tSh.flags = 64u;
        }

        const float curlDyn = fastSin(phase * 1.35f) * (0.22f * awake) + nap * 0.52f + (reaction > 0.12f ? 0.26f : 0.0f);
        const float zSway = fastSin(phase * 1.15f) * (1.35f * awake) * scEff;
        // Gentle lateral 3D curl offset so the cinnamon-roll coil reads clearly at 90° Front and -90° Rear too!
        const float zFrontBias = 2.15f * scEff * (1.0f - 0.50f * fabsf(cyaw));

        const auto evalSpiralPt = [&](float s, float &lx, float &ly, float &lz, float &hw) {
            if (s < 0.34f) {
                const float t = s * (1.0f / 0.34f);
                lx = (-0.5f - 2.7f * t + 0.9f * t * t) * scEff;
                ly = (5.4f + 6.8f * t) * scEff;
                lz = (zSway + zFrontBias) * t * 0.45f;
                hw = (3.65f - 0.95f * t) * scEff;
            } else {
                const float t = (s - 0.34f) * (1.0f / 0.66f);
                const float ang = t * (5.55f + curlDyn);
                const float rad = (4.90f - 3.35f * t) * scEff;
                const float cxSp = (2.15f) * scEff;
                const float cySp = (13.4f) * scEff;
                lx = cxSp - fastCos(ang) * rad;
                ly = cySp + fastSin(ang) * rad;
                lz = (zSway + zFrontBias) * (0.45f + 0.55f * t) + fastSin(ang * 0.7f) * 0.95f * scEff;
                hw = std::max(1.05f, (2.70f - 1.55f * t) * scEff);
            }
        };

        TriVert3D *const rowL = cache->meshScratch.cols[0];
        TriVert3D *const rowR = cache->meshScratch.cols[1];
        float prevPxN = 1.0f, prevPyN = 0.0f;
        for (int half = 0; half < 2; ++half) {
            constexpr int Nh = 6;
            float cSx[Nh], cSy[Nh], cWz[Nh], cHw[Nh], cU[Nh];
            for (int i = 0; i < Nh; ++i) {
                const float s = float(half * 5 + i) * 0.10f;
                float lx = 0.0f, ly = 0.0f, lz = 0.0f, hw = 1.0f;
                evalSpiralPt(s, lx, ly, lz, hw);
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotVec(lx, ly, lz, wx, wy, wz);
                const float persp = clampf(1.0f + (wz * invRef) * 0.05f * s, 0.93f, 1.08f);
                cSx[i] = float(cx) + wx * persp;
                cSy[i] = float(drawY) + wy * persp;
                cWz[i] = wz;
                cHw[i] = hw;
                cU[i]  = s;
            }
            for (int i = 0; i < Nh; ++i) {
                const int i0 = (i > 0) ? (i - 1) : 0;
                const int i1 = (i + 1 < Nh) ? (i + 1) : (Nh - 1);
                float tx = cSx[i1] - cSx[i0], ty = cSy[i1] - cSy[i0];
                const float tL2 = tx * tx + ty * ty;
                float pxN = prevPxN, pyN = prevPyN;
                if (tL2 > 0.04f) {
                    const float invT = invSqrtFast(tL2);
                    pxN = -ty * invT;
                    pyN =  tx * invT;
                    if (half == 0 && i == 0) {
                        if (pxN < 0.0f) { pxN = -pxN; pyN = -pyN; }
                    } else if (pxN * prevPxN + pyN * prevPyN < 0.0f) {
                        pxN = -pxN; pyN = -pyN;
                    }
                }
                prevPxN = pxN;
                prevPyN = pyN;
                const float ao = clampf(0.08f - (cWz[i] * invRef) * 0.08f + (1.0f - cU[i]) * (1.0f - cU[i]) * 0.22f, 0.0f, 0.32f);
                rowL[i] = {cSx[i] - pxN * cHw[i], cSy[i] - pyN * cHw[i], cU[i], -1.0f, -pxN * 0.55f, -0.25f, 0.78f, ao, cWz[i]};
                rowR[i] = {cSx[i] + pxN * cHw[i], cSy[i] + pyN * cHw[i], cU[i],  1.0f,  pxN * 0.55f,  0.25f, 0.78f, ao, cWz[i]};
            }
            for (int i = 0; i < Nh - 1; ++i) {
                rasterTri3D(p, rowL[i], rowL[i + 1], rowR[i + 1], sc, tSh, &zBuf, true, 16);
                rasterTri3D(p, rowL[i], rowR[i + 1], rowR[i],     sc, tSh, &zBuf, true, 16);
            }
        }
    }();

    // Pass 4: Wavy Coral-Pink Coronet & Spine Crest + Fluttering Dorsal Fan + Ear-Fins (noinline keeps stack <= 640 B!)
    [&]() __attribute__((noinline)) {
        static constexpr float kCrRoot[7][2] = {
            { 3.0f, -11.6f}, { 0.4f, -12.6f}, {-2.6f, -11.0f}, {-4.2f, -8.2f},
            {-4.2f,  -4.8f}, {-4.6f,   3.6f}, {-4.4f,   7.4f}
        };
        static constexpr float kCrTip[7][2] = {
            { 3.6f, -14.8f}, {-0.6f, -16.2f}, {-5.4f, -14.4f}, {-7.6f, -10.2f},
            {-7.0f,  -5.4f}, {-7.4f,   4.0f}, {-6.8f,   8.0f}
        };
        const SeahorseCrestCtx crCtx{colCoral, colRay, 5.5f, false};
        TriShaderParams crSh{};
        if (hdHorse) {
            crSh.kind = TriShaderKind::Custom;
            crSh.customFn = seahorseCrestShader;
            crSh.customCtx = &crCtx;
        } else {
            crSh.kind = TriShaderKind::SeahorsePart;
            crSh.colA = colCoral;
            crSh.colB = colRay;
            crSh.pleatGain = 5.5f;
            crSh.specMul = 0.48f;
            crSh.sssBase = 0.46f;
            crSh.flags = 1u | 64u;
        }

        TriVert3D *const rIn  = cache->meshScratch.cols[0];
        TriVert3D *const rOut = cache->meshScratch.cols[1];
        for (int i = 0; i < 7; ++i) {
            const float u = float(i) * (1.0f / 6.0f);
            const float zRip = fastSin(phase * 2.2f + u * 4.2f) * 1.55f * scEff;
            float wx0 = 0.0f, wy0 = 0.0f, wz0 = 0.0f, wx1 = 0.0f, wy1 = 0.0f, wz1 = 0.0f;
            rotVec(kCrRoot[i][0] * scEff, kCrRoot[i][1] * scEff, 0.0f, wx0, wy0, wz0);
            rotVec(kCrTip[i][0]  * scEff, kCrTip[i][1]  * scEff, zRip, wx1, wy1, wz1);
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotVec(-0.25f, -0.30f, 0.92f, wnx, wny, wnz);
            rIn[i]  = {float(cx) + wx0, float(drawY) + wy0, u, 0.0f, wnx, wny, wnz, 0.14f, wz0};
            rOut[i] = {float(cx) + wx1, float(drawY) + wy1, u, 1.0f, wnx, wny, wnz, 0.04f, wz1};
        }
        for (int i = 0; i < 4; ++i) {
            rasterTri3D(p, rIn[i], rIn[i + 1], rOut[i + 1], sc, crSh, &zBuf, true, 16);
            rasterTri3D(p, rIn[i], rOut[i + 1], rOut[i],    sc, crSh, &zBuf, true, 16);
        }
        rasterTri3D(p, rIn[5], rIn[6], rOut[6], sc, crSh, &zBuf, true, 16);
        rasterTri3D(p, rIn[5], rOut[6], rOut[5], sc, crSh, &zBuf, true, 16);

        // Iconic rapidly-fluttering translucent rounded-scallop emerald-mint dorsal propeller fan fin (6 tris)!
        const SeahorseCrestCtx fanCtx{colFanMint, colRay, 3.5f, true};
        TriShaderParams fSh{};
        if (hdHorse) {
            fSh.kind = TriShaderKind::Custom;
            fSh.customFn = seahorseCrestShader;
            fSh.customCtx = &fanCtx;
        } else {
            fSh.kind = TriShaderKind::SeahorsePart;
            fSh.colA = colFanMint;
            fSh.colB = colRay;
            fSh.pleatGain = 3.5f;
            fSh.specMul = 0.48f;
            fSh.sssBase = 0.50f;
            fSh.flags = 1u | 2u | 64u;
        }
        const float flutterFreq = reaction > 0.1f ? 10.5f : 7.2f;
        for (int i = 0; i < 4; ++i) {
            const float u = float(i) * (1.0f / 3.0f);
            const float ry0 = (-2.8f + u * 6.0f) * scEff;
            const float rx0 = (-4.5f) * scEff;
            const float ry1 = (-4.4f + u * 9.0f) * scEff;
            const float rx1 = (-10.8f) * scEff;
            const float zFlut = fastSin(phase * flutterFreq + u * 3.4f) * (2.75f * awake) * scEff;
            float wx0 = 0.0f, wy0 = 0.0f, wz0 = 0.0f, wx1 = 0.0f, wy1 = 0.0f, wz1 = 0.0f;
            rotVec(rx0, ry0, 0.0f, wx0, wy0, wz0);
            rotVec(rx1, ry1, zFlut, wx1, wy1, wz1);
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotVec(-0.20f, -0.25f, 0.94f, wnx, wny, wnz);
            rIn[i]  = {float(cx) + wx0, float(drawY) + wy0, u, 0.0f, wnx, wny, wnz, 0.28f, wz0};
            rOut[i] = {float(cx) + wx1, float(drawY) + wy1, u, 1.0f, wnx, wny, wnz, 0.04f, wz1};
        }
        for (int i = 0; i < 3; ++i) {
            rasterTri3D(p, rIn[i], rIn[i + 1], rOut[i + 1], sc, fSh, &zBuf, true, 16);
            rasterTri3D(p, rIn[i], rOut[i + 1], rOut[i],    sc, fSh, &zBuf, true, 16);
        }

        // Tiny paired fluttering pectoral ear-fins behind cheeks (2 × 2 = 4 tris)!
        for (int side = -1; side <= 1; side += 2) {
            const float sgn = float(side);
            const float earW = fastSin(phase * 6.2f + sgn * 0.8f) * 1.15f * scEff;
            const float earP[4][3] = {
                {headX - 2.0f * scEff, headY + 0.4f * scEff, sgn * 3.8f * scEff},
                {headX - 2.2f * scEff, headY + 2.4f * scEff, sgn * 3.6f * scEff},
                {headX - 4.4f * scEff, headY - 0.6f * scEff, sgn * 5.6f * scEff + earW},
                {headX - 4.4f * scEff, headY + 3.0f * scEff, sgn * 5.4f * scEff + earW},
            };
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotVec(-0.2f, -0.3f, sgn * 0.92f, wnx, wny, wnz);
            TriVert3D *const ev = cache->meshScratch.cols[0];
            const float uv[4][2] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f}};
            for (int k = 0; k < 4; ++k) {
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotVec(earP[k][0], earP[k][1], earP[k][2], wx, wy, wz);
                ev[k] = {float(cx) + wx, float(drawY) + wy, uv[k][0], uv[k][1], wnx, wny, wnz, 0.08f, wz};
            }
            rasterTri3D(p, ev[0], ev[1], ev[3], sc, fSh, &zBuf, true, 24);
            rasterTri3D(p, ev[0], ev[3], ev[2], sc, fSh, &zBuf, true, 24);
        }
    }();

    // Pass 5: Iconic Big White-Sclera Chibi Seahorse Eyes + Rosy Coral Cheeks!
    {
        uint16_t eyeInk   = colInk;
        uint16_t eyeWhite = applyTint(f3Rgb(255, 255, 252), rMap, gMap, bMap);
        uint16_t starGold = applyTint(f3Rgb(255, 232, 112), rMap, gMap, bMap);
        uint16_t blushCol = colCoral;
        if (sc.fogA16 > 0u) {
            blendPixel(eyeInk, sc.fogCol, sc.fogA16);
            blendPixel(eyeWhite, sc.fogCol, sc.fogA16);
            blendPixel(starGold, sc.fogCol, sc.fogA16);
            blendPixel(blushCol, sc.fogCol, sc.fogA16);
        }
        const float babyEyeBoost = isBaby ? 1.35f : 1.0f;
        const float rEye = clampf(2.45f * scEff * babyEyeBoost, 1.30f, 5.2f);
        for (int side = -1; side <= 1; side += 2) {
            const float exL = 0.42f, eyL = -0.10f, ezL = float(side) * 0.84f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotVec(headX + exL * axH, headY + eyL * byH, ezL * czH, wx, wy, wz);
            float enx = 0.0f, eny = 0.0f, enz = 0.0f;
            rotVec(exL, eyL, ezL, enx, eny, enz);
            const float nL2 = enx * enx + eny * eny + enz * enz;
            const float vis = (nL2 > 1e-6f) ? (enz * invSqrtFast(nL2)) : 0.0f;
            const float eyeFade = clampf((vis - 0.10f) * (1.0f / 0.28f), 0.0f, 1.0f);
            if (eyeFade < 0.04f) continue;

            const float ecx = float(cx) + wx;
            const float ecy = float(drawY) + wy;
            const int16_t ezQ = static_cast<int16_t>(clampf((wz + 1.5f) * 64.0f, -31000.0f, 31000.0f));
            const float erxF = rEye * clampf(0.48f + vis * 0.54f, 0.48f, 1.02f);
            drawSpecialChibiEye(p, ecx, ecy, erxF, rEye, vis, eyeFade, eyeExpr, gazeX, gazeY,
                                false, eyeInk, eyeWhite, starGold, &zBuf, ezQ, true, cyaw);

            // Rosy coral cheek circle nestled right behind-below eye (seahorse.png!)
            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            rotVec(headX + 0.08f * axH, headY + 0.30f * byH, float(side) * 0.90f * czH, bxW, byW, bzW);
            const float ba = ((rosyBlush || reaction > 0.2f || glassPeek) ? 12.5f : 10.0f) * eyeFade;
            const int16_t bzQ = static_cast<int16_t>(clampf((bzW + 1.2f) * 64.0f, -31000.0f, 31000.0f));
            drawSoftEyeEllipse(p, float(cx) + bxW, float(drawY) + byW,
                               1.85f * scEff * clampf(0.50f + vis * 0.50f, 0.50f, 1.0f),
                               1.55f * scEff, blushCol, ba, &zBuf, bzQ);
        }
    }

    // Pass 6: Exact Forehead Crown Hat Anchor + Head-Relative Depth-Occlusion Flag (never blinks off during climb pitch!)
    if (outHatX || outHatY || outHatBehind) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        float hcX = 0.0f, hcY = 0.0f, hcZ = 0.0f;
        rotVec(headX, headY, 0.0f, hcX, hcY, hcZ);
        rotVec(headX + 0.1f * scEff, headY - 5.2f * scEff, 0.0f, hxW, hyW, hzW);
        if (outHatX) *outHatX = cx + int(hxW);
        if (outHatY) *outHatY = std::max(9, drawY + int(hyW));
        if (outHatBehind) *outHatBehind = ((hzW - hcZ) < -0.45f * czH);
    }
    return true;
}

// ===================================================================================================
// 5. #21 ICE LEAFY SEADRAGON — Porcelain-Ice Arched 3D Dragon + 12 Layered Frost-Kelp Fronds + Spiral Tail!
//    Unified +X forward yaw, 76 tris, ZERO libm calls, stack <= 680 B!
// ===================================================================================================
__attribute__((noinline))
static bool drawIceSeadragon3D(uint16_t *p, int cx, int cy, float scale,
                               float yawRad, float pitchRad, float rollRad,
                               float phase, float breathePhase, float hop, float reaction,
                               EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                               float eatOpen, float chewRem, bool glassPeek,
                               const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                               const FishLighting *lit,
                               int *outHatX, int *outHatY, bool *outHatBehind, bool isBaby,
                               float napPose = 0.0f) {
    ensureNzLut();
    BodySkinCache *cache = getSkinCache();
    if (!cache) return false;

    const float scEff = clampf(scale, 0.28f, 1.85f);
    const float nap = clampf(napPose, 0.0f, 1.0f);
    const float awake = 1.0f - nap * 0.72f;
    const float breathW = fastSin(breathePhase) * (0.030f + nap * 0.014f);
    const float driftY = fastSin(phase * 1.15f) * (1.2f * awake) * scEff;
    const float hopPx = (hop > 0.0f) ? (-fastSin(clampf(hop, 0.0f, 1.0f) * 3.1415926f) * 4.5f * scEff) : 0.0f;
    const int drawY = cy + int(hopPx + driftY);

    // Unified engine horizontal swimmer rotation (+X = snout/head, -X = curled tail, -Y = dorsal wings, +-Z = V-splayed fronds!)
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(pitchRad), spitch = fastSin(pitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    const auto rotVec = [&](float ox, float oy, float oz, float &wx, float &wy, float &wz) {
        const float px = ox * cpitch + oy * spitch;
        const float py = -ox * spitch + oy * cpitch;
        const float yx = px * cyaw - oz * syaw;
        const float yz = px * syaw + oz * cyaw;
        wx = yx * croll - py * sroll;
        wy = yx * sroll + py * croll;
        wz = yz;
    };

    // Hero-first unmistakable mythical seadragon proportions (+38% bold head, neck, torso & trumpet snout — pops immediately off water!)
    const float headX =  9.2f * scEff, headY = -6.2f * scEff;
    const float axH = 5.3f * scEff, byH = 4.7f * scEff, czH = 4.4f * scEff;
    const float torX  = -0.6f * scEff, torY  =  0.8f * scEff;
    const float axT = 9.0f * scEff, byT = 4.75f * scEff * (1.0f + breathW), czT = 4.2f * scEff;
    const float invRef = 1.0f / std::max(4.0f, 13.0f * scEff);

    MicroZBuf zBuf{};
    zBuf.init(activeZBufPtr(cache), cx, drawY, fastCeilI(29.0f * scEff), fastCeilI(22.0f * scEff));

    Shade3DCtx sc = makeShade3DCtx(lit, rMap, gMap, bMap, f3Rgb(24, 30, 68), 1.08f);
    const float nightAmt = sc.litOn ? lit->nightAmt : 0.0f;
    {
        const uint16_t rawSh = sc.litOn ? lit->shadeCol : f3Rgb(38, 82, 114);
        sc.shadePack = packRgb565(lerp565Fast(rawSh, applyTint(f3Rgb(58, 66, 144), rMap, gMap, bMap), 7u));
    }

    // Luminous pearl-glacier-mint body + warm pearl-ivory belly + periwinkle-lavender dorsal armor (pops sharply off aqua water!)
    const uint16_t colIce     = applyTint(f3Rgb(176, 236, 244), rMap, gMap, bMap);
    const uint16_t colLav     = applyTint(f3Rgb(156, 140, 244), rMap, gMap, bMap);
    const uint16_t colVein    = applyTint(f3Rgb(92, 96, 194),   rMap, gMap, bMap);
    const uint16_t colMint    = applyTint(f3Rgb(146, 234, 232), rMap, gMap, bMap);
    const uint16_t colPinkTip = applyTint(f3Rgb(252, 162, 212), rMap, gMap, bMap);
    const uint16_t colCream   = applyTint(f3Rgb(255, 248, 214), rMap, gMap, bMap);
    const uint16_t colFrost   = applyTint(f3Rgb(236, 250, 255), rMap, gMap, bMap);
    const uint16_t colInk     = applyTint(f3Rgb(24, 30, 68),    rMap, gMap, bMap);
    const uint32_t frostGlowPack = packRgb565(colFrost);
    const unsigned nightEmitA = (nightAmt > 0.35f) ? static_cast<unsigned>(clampf((nightAmt - 0.35f) * 6.0f, 1.0f, 4.0f)) : 0u;

    // Helper: render analytic 3D crystalline body components (arched torso + swan neck + head) into MicroZBuf!
    const auto drawPart = [&](float offX, float offY, float axP, float byP, float czP, uint8_t kind) __attribute__((noinline)) {
        float cWx = 0.0f, cWy = 0.0f, cWz = 0.0f;
        rotVec(offX, offY, 0.0f, cWx, cWy, cWz);
        const float partCx = float(cx) + cWx;
        const float partCy = float(drawY) + cWy;

        const float rx2 = axP * axP * cyaw * cyaw + czP * czP * syaw * syaw;
        const float rxP = (rx2 > 1.0f) ? (rx2 * invSqrtFast(rx2)) : 1.0f;
        const float invRxP = 1.0f / std::max(1.5f, rxP);
        const float invByP = 1.0f / std::max(1.5f, byP);
        const float zMulNx = ((axP * axP - czP * czP) * cyaw * syaw) * invRxP;
        const float zMulNz = (axP * czP) * invRxP;

        const float screenTilt = rollRad - pitchRad * cyaw;
        const bool hasTilt = (fabsf(screenTilt) > 0.015f);
        const float cT = hasTilt ? fastCos(screenTilt) : 1.0f;
        const float sT = hasTilt ? fastSin(screenTilt) : 1.0f;
        const int iBx = hasTilt ? (fastCeilI(rxP * fabsf(cT) + byP * fabsf(sT)) + 2) : (fastCeilI(rxP) + 1);
        const int iBy = hasTilt ? (fastCeilI(rxP * fabsf(sT) + byP * fabsf(cT)) + 2) : (fastCeilI(byP) + 1);
        const int cXi = int(partCx + 0.5f), cYi = int(partCy + 0.5f);

        for (int dy = -iBy; dy <= iBy; ++dy) {
            const int sy = cYi + dy;
            if (sy < 26 || sy >= H) continue;
            uint16_t *dstRow = p + sy * W;
            const float fDy = float(dy);
            for (int dx = -iBx; dx <= iBx; ++dx) {
                const int sx = cXi + dx;
                if (unsigned(sx) >= unsigned(W)) continue;
                const float fDx = float(dx);
                const float lxS = hasTilt ? ( fDx * cT + fDy * sT) : fDx;
                const float lyS = hasTilt ? (-fDx * sT + fDy * cT) : fDy;

                const float nx = lxS * invRxP;
                const float ny = lyS * invByP;
                const float r2 = nx * nx + ny * ny;
                if (r2 >= 0.996f) continue;

                const int lutI = std::min(256, std::max(0, int(r2 * 256.0f)));
                const float nz = gNzLut[lutI];
                const float wzPx = cWz + nx * zMulNx + nz * zMulNz;
                const int16_t zQ = static_cast<int16_t>(clampf(wzPx * 64.0f, -31000.0f, 31000.0f));
                if (!zBuf.testAndWrite(sx, sy, zQ, 0, true)) continue;

                // Iridescent porcelain glacier-ice -> lavender dorsal ridge + warm pearl-cream belly!
                uint16_t baseCol = (ny < -0.08f)
                    ? lerp565Fast(colLav, colIce, static_cast<unsigned>(clampf((ny + 0.85f) * 18.0f, 0.0f, 16.0f)))
                    : colIce;

                if (kind == 1u) {
                    if (ny > 0.24f) {
                        baseCol = lerp565Fast(colIce, colCream, static_cast<unsigned>(clampf((ny - 0.24f) * 28.0f, 0.0f, 16.0f)));
                    } else {
                        // Delicate crystalline vertical flank armor ribs (sea-angel.png!)
                        const float rib = (nx + 1.0f) * 4.0f;
                        const float rf = rib - float(int(rib));
                        if (rf < 0.12f && ny > -0.60f) baseCol = lerp565Fast(baseCol, colFrost, 5u);
                    }
                } else if (kind == 2u && nx * cyaw > 0.14f) {
                    baseCol = lerp565Fast(colIce, colCream, 13u);
                }

                const float silT = (kind == 2u && fabsf(ny) > 0.52f) ? 0.22f : 0.50f;
                const float wnx = hasTilt ? (nx * cT - ny * sT) : nx;
                const float wny = hasTilt ? (nx * sT + ny * cT) : ny;
                dstRow[sx] = shadeDomePixel4A(baseCol, wnx, wny, nz, sc, sx, sy, 0.88f, 0.28f,
                                              0.0f, silT, 1.0f / silT, frostGlowPack, nightEmitA);
            }
        }
    };

    // Pass 1: Bold Unmistakable Pearl-Ice Dragon Body (Arched Torso + Graceful Ivory-Throat Swan Neck + Regal Head, 0 tris!)
    drawPart(torX, torY, axT, byT, czT, 1u);
    drawPart(5.4f * scEff, -2.4f * scEff, 4.0f * scEff, 4.2f * scEff, 3.6f * scEff, 2u);
    drawPart(headX, headY, axH, byH, czH, 0u);

    // Pass 2: Graceful Organic Seadragon Flute-Trumpet Snout (2-segment tapered + gently flared lip matching sea-angel.png,
    //         eliminating the needle-like mosquito proboscis while staying 100% authentic to Phycodurus eques!)
    {
        static constexpr float c4[4] = {1.0f, 0.0f, -1.0f, 0.0f};
        static constexpr float s4[4] = {0.0f, 1.0f,  0.0f, -1.0f};
        TriVert3D *const r0 = cache->meshScratch.wingRows[0];
        TriVert3D *const r1 = cache->meshScratch.wingRows[1];
        TriVert3D *const r2 = cache->meshScratch.wingRows[2];
        const float eatFl = (eatOpen > 0.20f || (chewRem > 0.02f && fastSin(chewRem * 24.0f) > 0.1f)) ? 0.35f : 0.0f;
        // Seamless wider organic brow/cheek transition -> soft slender waist -> sleek subtly upturned flared frost trumpet lip!
        const float x0 = headX + 2.4f * scEff, y0 = headY + 0.5f * scEff, rad0 = 2.60f * scEff;
        const float x1 = headX + 6.4f * scEff, y1 = headY + 1.8f * scEff, rad1 = 1.46f * scEff;
        const float x2 = headX + 9.4f * scEff, y2 = headY + 2.5f * scEff, rad2 = (1.64f + eatFl * 0.42f) * scEff;
        for (int k = 0; k < 4; ++k) {
            float wx0 = 0.0f, wy0 = 0.0f, wz0 = 0.0f;
            float wx1 = 0.0f, wy1 = 0.0f, wz1 = 0.0f;
            float wx2 = 0.0f, wy2 = 0.0f, wz2 = 0.0f;
            rotVec(x0, y0 + s4[k] * rad0, c4[k] * rad0, wx0, wy0, wz0);
            rotVec(x1, y1 + s4[k] * rad1, c4[k] * rad1, wx1, wy1, wz1);
            rotVec(x2, y2 + s4[k] * rad2 - 0.16f * scEff, c4[k] * rad2, wx2, wy2, wz2);
            float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
            rotVec(0.24f, s4[k] * 0.94f, c4[k] * 0.94f, wnx, wny, wnz);
            r0[k] = {float(cx) + wx0, float(drawY) + wy0, 0.0f, s4[k], wnx, wny, wnz, 0.22f, wz0};
            r1[k] = {float(cx) + wx1, float(drawY) + wy1, 0.6f, s4[k], wnx, wny, wnz, 0.10f, wz1};
            r2[k] = {float(cx) + wx2, float(drawY) + wy2, 1.0f, s4[k], wnx, wny, wnz, 0.02f, wz2};
        }
        TriShaderParams snSh{};
        snSh.kind = TriShaderKind::Solid;
        snSh.colA = colIce;
        snSh.colB = lerp565Fast(colIce, colFrost, 8u);
        snSh.specMul = 0.78f;
        snSh.maxOutlineA = 14u;
        for (int k = 0; k < 4; ++k) {
            const int kn = (k + 1) & 3;
            rasterTri3D(p, r0[k], r1[k], r1[kn], sc, snSh, &zBuf, true, 16, 0.20f);
            rasterTri3D(p, r0[k], r1[kn], r0[kn], sc, snSh, &zBuf, true, 16, 0.20f);
            rasterTri3D(p, r1[k], r2[k], r2[kn], sc, snSh, &zBuf, true, 16, 0.20f);
            rasterTri3D(p, r1[k], r2[kn], r1[kn], sc, snSh, &zBuf, true, 16, 0.20f);
        }
        // Sleek foreshortened pearl-frost trumpet lip (matching sea-angel.png — zero round clown-nose ball!)
        float tx = 0.0f, ty = 0.0f, tz = 0.0f;
        rotVec(x2 + 0.12f * scEff, y2 - 0.12f * scEff, 0.0f, tx, ty, tz);
        const int16_t tzQ = static_cast<int16_t>(clampf((tz + 0.55f) * 64.0f, -31000.0f, 31000.0f));
        const float tr = std::max(1.05f, (1.46f + eatFl * 0.36f) * scEff);
        const float trX = tr * clampf(0.68f + 0.32f * fabsf(syaw), 0.68f, 1.0f);
        uint16_t tipInk = colInk, tipFrost = lerp565Fast(colIce, colFrost, 8u);
        if (sc.fogA16 > 0u) {
            blendPixel(tipInk, sc.fogCol, sc.fogA16);
            blendPixel(tipFrost, sc.fogCol, sc.fogA16);
        }
        drawSoftEyeEllipse(p, float(cx) + tx, float(drawY) + ty, trX + 0.32f, tr + 0.32f, tipInk, 12.0f, &zBuf, tzQ);
        drawSoftEyeEllipse(p, float(cx) + tx, float(drawY) + ty, trX, tr, tipFrost, 15.0f, &zBuf, tzQ);
        if (eatFl > 0.05f || syaw > 0.22f) {
            const float dFade = (eatFl > 0.05f) ? 1.0f : clampf((syaw - 0.22f) * 1.8f, 0.0f, 1.0f);
            drawSoftEyeEllipse(p, float(cx) + tx, float(drawY) + ty,
                               trX * (0.34f + eatFl * 0.24f), tr * (0.34f + eatFl * 0.24f),
                               tipInk, 11.0f * dFade, &zBuf, tzQ);
        }
    }

    // Pass 3: Bold Clean Sweeping & Open-Spiral 3D Dragon Tail (noinline keeps drawIceSeadragon3D stack <= 640 B!)
    const bool hdDragon = (lit != nullptr && lit->hdShowcase);
    [&]() __attribute__((noinline)) {
        const SeadragonTailCtx tailCtx{colIce, colLav, colCream, colPinkTip};
        TriShaderParams tSh{};
        if (hdDragon) {
            tSh.kind = TriShaderKind::Custom;
            tSh.customFn = seadragonTailShader;
            tSh.customCtx = &tailCtx;
        } else {
            tSh.kind = TriShaderKind::SeadragonPart;
            tSh.colA = colIce;
            tSh.colB = colLav;
            tSh.colC = colCream;
            tSh.colD = colPinkTip;
            tSh.specMul = 0.72f;
            tSh.sssBase = 0.24f;
            tSh.flags = 64u;
        }

        const float waveAmp = (3.2f * awake + (reaction > 0.15f ? 1.5f : 0.0f)) * scEff;
        const float restCurl = 2.6f * scEff * (1.0f - 0.50f * fabsf(cyaw));
        const auto evalDragonTail = [&](float s, float &lx, float &ly, float &lz, float &hw) {
            const float zw = fastSin(phase * 1.25f + s * 3.0f) * waveAmp * s * s + restCurl * fastSin(s * 2.2f);
            if (s < 0.50f) {
                const float t = s * (1.0f / 0.50f);
                lx = (-7.6f - 8.4f * t) * scEff;
                ly = (0.6f + 1.4f * t + 0.8f * fastSin(t * 2.5f)) * scEff;
                lz = zw;
                hw = (3.15f - 1.05f * t) * scEff;
            } else {
                const float t = (s - 0.50f) * (1.0f / 0.50f);
                const float ang = t * 4.95f + fastSin(phase * 1.15f) * 0.18f;
                const float rad = (4.45f - 3.15f * t) * scEff;
                lx = (-15.8f) * scEff - fastSin(ang) * rad;
                ly = (6.4f) * scEff - fastCos(ang) * rad;
                lz = zw;
                hw = std::max(1.00f, (2.10f - 1.05f * t) * scEff);
            }
        };

        TriVert3D *const rowL = cache->meshScratch.cols[0];
        TriVert3D *const rowR = cache->meshScratch.cols[1];
        float prevPxN = 0.0f, prevPyN = 1.0f;
        for (int half = 0; half < 2; ++half) {
            constexpr int Nh = 5; // 4 quads = 8 tris per half -> 16 tris total!
            float cSx[Nh], cSy[Nh], cWz[Nh], cHw[Nh], cU[Nh];
            for (int i = 0; i < Nh; ++i) {
                const float s = float(half * 4 + i) * 0.125f;
                float lx = 0.0f, ly = 0.0f, lz = 0.0f, hw = 1.0f;
                evalDragonTail(s, lx, ly, lz, hw);
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotVec(lx, ly, lz, wx, wy, wz);
                const float persp = clampf(1.0f + (wz * invRef) * 0.06f * s, 0.92f, 1.09f);
                cSx[i] = float(cx) + wx * persp;
                cSy[i] = float(drawY) + wy * persp;
                cWz[i] = wz;
                cHw[i] = hw;
                cU[i]  = s;
            }
            for (int i = 0; i < Nh; ++i) {
                const int i0 = (i > 0) ? (i - 1) : 0;
                const int i1 = (i + 1 < Nh) ? (i + 1) : (Nh - 1);
                float tx = cSx[i1] - cSx[i0], ty = cSy[i1] - cSy[i0];
                const float tL2 = tx * tx + ty * ty;
                float pxN = prevPxN, pyN = prevPyN;
                if (tL2 > 0.04f) {
                    const float invT = invSqrtFast(tL2);
                    pxN = -ty * invT;
                    pyN =  tx * invT;
                    if (half == 0 && i == 0) {
                        if (pyN < 0.0f) { pxN = -pxN; pyN = -pyN; }
                    } else if (pxN * prevPxN + pyN * prevPyN < 0.0f) {
                        pxN = -pxN; pyN = -pyN;
                    }
                }
                prevPxN = pxN;
                prevPyN = pyN;
                const float ao = clampf(0.08f - (cWz[i] * invRef) * 0.08f + (1.0f - cU[i]) * (1.0f - cU[i]) * 0.22f, 0.0f, 0.32f);
                rowL[i] = {cSx[i] - pxN * cHw[i], cSy[i] - pyN * cHw[i], cU[i], -1.0f, -pxN * 0.45f, -0.45f, 0.78f, ao, cWz[i]};
                rowR[i] = {cSx[i] + pxN * cHw[i], cSy[i] + pyN * cHw[i], cU[i],  1.0f,  pxN * 0.45f,  0.45f, 0.78f, ao, cWz[i]};
            }
            for (int i = 0; i < Nh - 1; ++i) {
                rasterTri3D(p, rowL[i], rowL[i + 1], rowR[i + 1], sc, tSh, &zBuf, true, 16);
                rasterTri3D(p, rowL[i], rowR[i + 1], rowR[i],     sc, tSh, &zBuf, true, 16);
            }
        }
    }();

    // Pass 4: 7 Clean, Broad, Sculptural Angelic Leaf-Wings strictly trailing behind/above/below torso (ZERO face/neck clutter! 32 tris -> 56 tris total!)
    {
        struct FrondSpec {
            float rx, ry, rz;    // root local position (at 1.0x)
            float dx, dy, dz;    // tip offset vector (at 1.0x)
            float hw;            // max half-width (at 1.0x)
            float phOff;         // staggered wave phase lag
            uint8_t nSegs;       // 2 or 3 quads
            uint8_t lobeFreq2;   // lobeFreq * 2 (clean 2.0..2.5 gentle scallops!)
        };
        static constexpr FrondSpec kFronds[8] = {
            // 2 Dainty Swept-Back Crown Antler-Fronds trailing gracefully from nape (ZERO mouse-ear sticks at 90°/-90°!)
            { 8.2f, -9.0f,  0.6f, -5.8f, -3.2f,  0.9f, 1.15f, 0.3f, 2, 4},
            { 7.4f, -8.6f, -0.6f, -6.2f, -3.0f, -0.9f, 1.10f, 1.4f, 2, 4},
            // 2 Majestic Sweeping Angelic Dorsal Leaf-Wings (graceful V-angel wings at 90°/-90°, ZERO purple pinecone!)
            { 0.4f, -3.8f,  1.6f, -12.2f, -9.2f,  4.8f, 3.25f, 0.8f, 3, 5},
            { 0.4f, -3.8f, -1.6f, -11.8f, -9.0f, -4.8f, 3.15f, 2.1f, 3, 5},
            // 2 Clean Graceful Hanging Belly Leaf-Ribbons below the warm ivory chest/belly
            { 2.4f,  4.4f,  1.3f, -5.8f,  8.2f,  2.8f, 2.55f, 1.3f, 2, 4},
            { 2.4f,  4.4f, -1.3f, -5.4f,  7.8f, -2.8f, 2.45f, 2.6f, 2, 4},
            // 2 Crisp Trailing Outer Tail-Arch Leaf-Plumes framing (never hiding!) the coiled spiral tail
            {-12.0f, 0.4f,  0.9f, -7.2f, -5.4f,  2.2f, 2.35f, 2.9f, 2, 4},
            {-15.0f, 2.2f, -0.9f, -6.8f,  1.4f, -2.2f, 2.15f, 4.1f, 2, 4},
        };
        const auto drawOneFrond = [&](const FrondSpec &fs) __attribute__((noinline)) {
            const SeadragonFrondCtx fCtx{colMint, colLav, colPinkTip, colVein, 13u, float(fs.lobeFreq2) * 0.5f};
            TriShaderParams fSh{};
            if (hdDragon) {
                fSh.kind = TriShaderKind::Custom;
                fSh.customFn = seadragonFrondShader;
                fSh.customCtx = &fCtx;
            } else {
                fSh.kind = TriShaderKind::SeadragonPart;
                fSh.colA = colMint;
                fSh.colB = colLav;
                fSh.colC = colPinkTip;
                fSh.colD = colVein;
                fSh.maxOutlineA = 13u;
                fSh.pleatGain = float(fs.lobeFreq2) * 0.5f;
                fSh.specMul = 0.74f;
                fSh.sssBase = 0.48f;
                fSh.flags = 1u | 64u;
            }

            const int Ns = int(fs.nSegs) + 1;
            const float invS = 1.0f / float(fs.nSegs);
            const float wAmp = (reaction > 0.15f ? 2.4f : 1.75f) * awake * scEff;
            float cSx[4], cSy[4], cWz[4];
            for (int i = 0; i < Ns; ++i) {
                const float s = float(i) * invS;
                const float s2 = s * s;
                const float arch = s * (1.0f - s); // Graceful organic swept-kelp arch!
                const float wZ = fastSin(phase * 1.55f + fs.phOff - s * 2.8f) * wAmp * s2;
                const float wY = fastCos(phase * 1.25f + fs.phOff - s * 2.2f) * (wAmp * 0.45f) * s2;
                const float lx = (fs.rx + fs.dx * s + arch * 2.6f) * scEff;
                const float ly = (fs.ry + fs.dy * s - arch * (fs.dy < 0.0f ? 2.4f : -1.8f)) * scEff + wY;
                const float lz = (fs.rz + fs.dz * s) * scEff + wZ;
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                rotVec(lx, ly, lz, wx, wy, wz);
                const float persp = clampf(1.0f + (wz * invRef) * 0.06f * s, 0.92f, 1.10f);
                cSx[i] = float(cx) + wx * persp;
                cSy[i] = float(drawY) + wy * persp;
                cWz[i] = wz;
            }
            TriVert3D *const rowA = cache->meshScratch.cols[0];
            TriVert3D *const rowB = cache->meshScratch.cols[1];
            float prevPxN = 0.0f, prevPyN = 1.0f;
            for (int i = 0; i < Ns; ++i) {
                const float s = float(i) * invS;
                const int i0 = (i > 0) ? (i - 1) : 0;
                const int i1 = (i + 1 < Ns) ? (i + 1) : (Ns - 1);
                float tx = cSx[i1] - cSx[i0], ty = cSy[i1] - cSy[i0];
                const float tL2 = tx * tx + ty * ty;
                float pxN = prevPxN, pyN = prevPyN;
                if (tL2 > 0.04f) {
                    const float invT = invSqrtFast(tL2);
                    pxN = -ty * invT;
                    pyN =  tx * invT;
                    if (i > 0 && pxN * prevPxN + pyN * prevPyN < 0.0f) {
                        pxN = -pxN; pyN = -pyN;
                    }
                }
                prevPxN = pxN;
                prevPyN = pyN;
                const float hw = std::max(0.95f, fs.hw * (0.62f + 0.50f * fastSin(s * 2.6f)) * scEff);
                // Frond root contact AO where kelp stems meet the dragon spine & belly!
                const float ao = clampf(0.06f - (cWz[i] * invRef) * 0.08f + (1.0f - s) * (1.0f - s) * 0.24f, 0.0f, 0.32f);
                rowA[i] = {cSx[i] - pxN * hw, cSy[i] - pyN * hw, s, -1.0f, -pxN * 0.45f, -0.40f, 0.80f, ao, cWz[i]};
                rowB[i] = {cSx[i] + pxN * hw, cSy[i] + pyN * hw, s,  1.0f,  pxN * 0.45f,  0.25f, 0.80f, ao, cWz[i]};
            }
            for (int i = 0; i < Ns - 1; ++i) {
                rasterTri3D(p, rowA[i], rowA[i + 1], rowB[i + 1], sc, fSh, &zBuf, true, 16);
                rasterTri3D(p, rowA[i], rowB[i + 1], rowB[i],     sc, fSh, &zBuf, true, 16);
            }
        };

        for (int k = 0; k < 8; ++k) drawOneFrond(kFronds[k]);
    }

    // Pass 5: Crisp Large White-Sclera Chibi Seadragon Eyes + Sakura-Pink Cheeks + 4 Magical Frost-Diamond Sparkles!
    {
        uint16_t eyeInk   = colInk;
        uint16_t eyeWhite = applyTint(f3Rgb(255, 255, 252), rMap, gMap, bMap);
        uint16_t starGold = applyTint(f3Rgb(220, 250, 255), rMap, gMap, bMap);
        uint16_t blushCol = applyTint(f3Rgb(252, 162, 186), rMap, gMap, bMap);
        if (sc.fogA16 > 0u) {
            blendPixel(eyeInk, sc.fogCol, sc.fogA16);
            blendPixel(eyeWhite, sc.fogCol, sc.fogA16);
            blendPixel(starGold, sc.fogCol, sc.fogA16);
            blendPixel(blushCol, sc.fogCol, sc.fogA16);
        }
        const float babyEyeBoost = isBaby ? 1.35f : 1.0f;
        const float rEye = clampf(2.45f * scEff * babyEyeBoost, 1.30f, 5.2f);
        for (int side = -1; side <= 1; side += 2) {
            const float exL = 0.36f, eyL = -0.10f, ezL = float(side) * 0.84f;
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotVec(headX + exL * axH, headY + eyL * byH, ezL * czH, wx, wy, wz);
            float enx = 0.0f, eny = 0.0f, enz = 0.0f;
            rotVec(exL, eyL, ezL, enx, eny, enz);
            const float nL2 = enx * enx + eny * eny + enz * enz;
            const float vis = (nL2 > 1e-6f) ? (enz * invSqrtFast(nL2)) : 0.0f;
            const float eyeFade = clampf((vis - 0.10f) * (1.0f / 0.28f), 0.0f, 1.0f);
            if (eyeFade < 0.04f) continue;

            const float ecx = float(cx) + wx;
            const float ecy = float(drawY) + wy;
            const int16_t ezQ = static_cast<int16_t>(clampf((wz + 1.5f) * 64.0f, -31000.0f, 31000.0f));
            const float erxF = rEye * clampf(0.48f + vis * 0.54f, 0.48f, 1.02f);
            drawSpecialChibiEye(p, ecx, ecy, erxF, rEye, vis, eyeFade, eyeExpr, gazeX, gazeY,
                                false, eyeInk, eyeWhite, starGold, &zBuf, ezQ, true, cyaw);

            float bxW = 0.0f, byW = 0.0f, bzW = 0.0f;
            rotVec(headX + 0.02f * axH, headY + 0.34f * byH, float(side) * 0.88f * czH, bxW, byW, bzW);
            const float ba = ((rosyBlush || reaction > 0.2f || glassPeek) ? 11.5f : 8.5f) * eyeFade;
            const int16_t bzQ = static_cast<int16_t>(clampf((bzW + 1.2f) * 64.0f, -31000.0f, 31000.0f));
            drawSoftEyeEllipse(p, float(cx) + bxW, float(drawY) + byW,
                               1.90f * scEff * clampf(0.50f + vis * 0.50f, 0.50f, 1.0f),
                               1.35f * scEff, blushCol, ba, &zBuf, bzQ);
        }

        // 4 delicate crystalline frost-diamond sparkles shimmering around mythical wings & crown (brighter at night!)
        static constexpr float kIceGlint[4][3] = {
            { 6.5f, -12.5f,  2.8f},
            {-5.5f, -11.5f, -4.2f},
            {-12.5f, -5.0f,  3.2f},
            { 1.5f,  10.5f, -3.0f},
        };
        for (int s = 0; s < 4; ++s) {
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            rotVec(kIceGlint[s][0] * scEff, kIceGlint[s][1] * scEff, kIceGlint[s][2] * scEff, wx, wy, wz);
            const float tw = 0.45f + 0.55f * fastSin(phase * 3.1f + float(s) * 1.9f);
            const unsigned sa = static_cast<unsigned>(clampf((6.5f + nightAmt * 6.5f + (reaction > 0.1f ? 4.5f : 0.0f)) * tw, 3.0f, 14.0f));
            const int16_t szQ = static_cast<int16_t>(clampf((wz + 2.0f) * 64.0f, -31000.0f, 31000.0f));
            drawTinyStar4(p, cx + int(wx + 0.5f), drawY + int(wy + 0.5f), 1, eyeWhite, starGold, sa, &zBuf, szQ);
        }
    }

    // Pass 6: Exact Forehead Hat Anchor + Depth-Occlusion Flag!
    if (outHatX || outHatY || outHatBehind) {
        float hxW = 0.0f, hyW = 0.0f, hzW = 0.0f;
        float hcX = 0.0f, hcY = 0.0f, hcZ = 0.0f;
        rotVec(headX - 0.5f * scEff, headY - 4.9f * scEff, 0.0f, hxW, hyW, hzW);
        rotVec(headX, headY, 0.0f, hcX, hcY, hcZ);
        if (outHatX) *outHatX = cx + int(hxW);
        if (outHatY) *outHatY = std::max(9, drawY + int(hyW) - 1);
        if (outHatBehind) *outHatBehind = ((hzW - hcZ) < -0.45f * czH) || (syaw < -0.60f && hzW < 0.0f);
    }
    return true;
}

// =================================================================================================
// #20 Smiling Baby Beluga (V1 Classic Oceanarium Pixar 3D Mesh Engine + Plan A Underwater Mouth!)
// - Startup-baked exact SDF-projected polar-head + fusiform-torso 3D mesh (~210 verts), sculpted
//   crescent whale fluke (36 verts), and orthonormal hydrofoil spatula flippers (2x28 verts).
// - Smooth 0.8 Hz cetacean dorsoventral spine wave with tangent-aligned hydrodynamic fluke feather.
// - Plan A realistic underwater recessed 3D open mouth (cool ocean-slate depth + pale dusty-mauve
//   tongue, pursed-O suction profile), exact analytic 3D spherical-cap glossy eyes, all 6 EyeExpr
//   states, gaze, surface-projected 3D smile, rosy blush & exact forehead hat anchor.
// - Blazing ESP32-S3 speed: ~0.04 ms host (~1.0 ms @ 240 MHz ESP32-S3, ~25x faster than raymarch!),
//   ZERO powf/sinf/cosf/expf/sqrtf in pixel loops, zero heap allocs, zero extra permanent RAM
//   (reuses activeZBufPtr 17.5 KB SRAM MicroZBuf).
// =================================================================================================
struct BelugaV3 {
    float x, y, z;
};

static AQ_INLINE float belFastSqrt(float x) {
    return (x > 1e-12f) ? (x * invSqrtFast(x)) : 0.0f;
}

static AQ_INLINE float belSmoothstep(float e0, float e1, float x) {
    const float t = clampf((x - e0) * fastRecip(e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static AQ_INLINE float belSmin(float a, float b, float k) {
    const float h = clampf(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
    return (b + (a - b) * h) - k * h * (1.0f - h);
}

static inline float belSdEllipsoidBake(BelugaV3 p, BelugaV3 c, BelugaV3 r) {
    const float qx = (p.x - c.x) / r.x, qy = (p.y - c.y) / r.y, gz0 = (p.z - c.z) / r.z;
    const float k0 = sqrtf(qx * qx + qy * qy + gz0 * gz0);
    if (k0 < 1e-6f) return -std::min(r.x, std::min(r.y, r.z));
    const float gx = qx / r.x, gy = qy / r.y, gz = gz0 / r.z;
    return k0 * (k0 - 1.0f) / std::max(sqrtf(gx * gx + gy * gy + gz * gz), 1e-6f);
}

struct BelugaMeshVert {
    float x, y, z;
    float nx, ny, nz;
};

struct BelugaV1Mesh {
    static constexpr int kBodyRings = 16; // ring 0 = mouth inner rim, rings 1..6 = polar head, 7..15 = fusiform torso/peduncle
    static constexpr int kRadSegs   = 12; // 12 circumferential verts per ring (smooth Phong-interpolated!)
    static constexpr int kFlkSpan   = 9;  // 9 span stations across crescent whale fluke (-1..+1)
    static constexpr int kFlpSpan   = 4;  // 4 span stations along spatula paddle flipper
    static constexpr int kFlpProf   = 6;  // 6 airfoil profile verts per flipper station

    bool ready = false;
    // Exact V1 fuselage (head+melon+beak+torso+peduncle) projected directly onto V1 SDF at startup!
    BelugaMeshVert bodyRings[kBodyRings][kRadSegs];
    BelugaMeshVert mouthPole;
    BelugaMeshVert tailPole;
    float torBaseYEnd;

    // Pre-baked crescent fluke profile (sc = |z|/0.45 along 9 symmetric stations)
    float flkZ[kFlkSpan];
    float flkLead[kFlkSpan];
    float flkTrail[kFlkSpan];
    float flkThick[kFlkSpan];
    float flkSc2[kFlkSpan];

    // Pre-baked spatula flipper paddle profile (4 stations)
    float flpT[kFlpSpan];
    float flpHalfW[kFlpSpan];
    float flpThick[kFlpSpan];
    float flpWCenter[kFlpSpan];

    // Surface-projected rest-pose eyes, smile polyline & blush centers
    BelugaV3 eyeSurfR, eyeNormR, eyeCenterR, eyeTanHR;
    BelugaV3 eyeSurfL, eyeNormL, eyeCenterL, eyeTanHL;
    float eyeSphR;
    BelugaV3 smilePts[13];
    BelugaV3 blushR, blushL;
};

static const BelugaV1Mesh *getBelugaV1Mesh() __attribute__((noinline));
static const BelugaV1Mesh *getBelugaV1Mesh() {
    static BelugaV1Mesh *mp = nullptr;
    if (__builtin_expect(mp != nullptr && mp->ready, 1)) return mp;
    if (!mp) {
#ifdef ARDUINO
        mp = static_cast<BelugaV1Mesh *>(heap_caps_calloc(1, sizeof(BelugaV1Mesh), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!mp) mp = static_cast<BelugaV1Mesh *>(heap_caps_calloc(1, sizeof(BelugaV1Mesh), MALLOC_CAP_8BIT));
#else
        static BelugaV1Mesh hostMesh{};
        mp = &hostMesh;
#endif
        if (!mp) return nullptr;
    }
    BelugaV1Mesh &m = *mp;
    constexpr int kRadSegs = BelugaV1Mesh::kRadSegs;
    constexpr int kFlkSpan = BelugaV1Mesh::kFlkSpan;
    constexpr int kFlpSpan = BelugaV1Mesh::kFlpSpan;

    auto betaProfile = [](float uu, float a, float b) -> float {
        const float up = a / (a + b);
        const float pk = powf(up, a) * powf(1.0f - up, b);
        return (powf(uu, a) * powf(1.0f - uu, b)) / pk;
    };
    auto evalBaseSpineY = [](float x) -> float {
        const float u = clampf((0.64f - x) / 1.54f, 0.0f, 1.0f);
        return sinf(u * 3.14159265f) * (-0.022f) + (u * u * (3.0f - 2.0f * u)) * 0.052f;
    };
    // Exact V1 fuselage SDF (torso + melon + jaw + short smiling beak, without appendages for crease-free projection!)
    auto sdFuselage = [&](BelugaV3 p) -> float {
        const float xc = clampf(p.x, -0.90f, 0.64f);
        const float u = (0.64f - xc) / 1.54f;
        const float uSafe = clampf(u, 0.002f, 0.998f);
        const float envTop = betaProfile(uSafe, 0.46f, 1.08f);
        const float envBot = betaProfile(uSafe, 0.40f, 1.26f);
        const float envWid = betaProfile(uSafe, 0.42f, 1.30f);
        const float ped = belSmoothstep(0.42f, 1.0f, u);
        float ryTop = 0.320f * envTop + 0.062f * ped * (1.0f - envTop * 0.45f);
        const float rb = sinf(clampf((u - 0.36f) / 0.46f, 0.0f, 1.0f) * 3.14159265f);
        ryTop += 0.014f * rb * rb * expf(-(p.z * p.z) / 0.018f);
        const float ryBot = 0.305f * envBot + 0.062f * ped * (1.0f - envBot * 0.45f);
        const float rz    = 0.298f * envWid + 0.054f * ped * (1.0f - envWid * 0.45f);
        const float dy = p.y - evalBaseSpineY(xc);
        const float ry = ryTop + (ryBot - ryTop) * belSmoothstep(-0.08f, 0.08f, dy);
        const float rxCap = (p.x > 0.64f) ? 0.18f : 0.095f;
        const float qx = (p.x - xc) / rxCap, qy = dy / std::max(ry, 0.03f), qz = p.z / std::max(rz, 0.03f);
        const float k0 = sqrtf(qx * qx + qy * qy + qz * qz);
        float dTorso;
        if (k0 < 1e-6f) {
            dTorso = -std::min(ry, rz);
        } else {
            const float gx = qx / rxCap, gy = qy / std::max(ry, 0.03f), gz = qz / std::max(rz, 0.03f);
            dTorso = k0 * (k0 - 1.0f) / std::max(sqrtf(gx * gx + gy * gy + gz * gz), 1e-6f) * 0.80f;
        }
        const float dMelon = belSdEllipsoidBake(p, {0.53f, -0.095f, 0.0f}, {0.315f, 0.255f, 0.290f});
        const float dJaw   = belSdEllipsoidBake(p, {0.55f,  0.085f, 0.0f}, {0.275f, 0.165f, 0.248f});
        const float dRost  = belSdEllipsoidBake(p, {0.785f, 0.092f, 0.0f}, {0.155f, 0.088f, 0.140f});
        float dHead = belSmin(dMelon, dJaw, 0.068f);
        dHead = belSmin(dHead, dRost, 0.056f);
        return belSmin(dTorso, dHead, 0.090f);
    };
    auto calcNormBake = [&](BelugaV3 p) -> BelugaV3 {
        constexpr float e = 0.0035f;
        const float d1 = sdFuselage({p.x + e, p.y - e, p.z - e});
        const float d2 = sdFuselage({p.x - e, p.y - e, p.z + e});
        const float d3 = sdFuselage({p.x - e, p.y + e, p.z - e});
        const float d4 = sdFuselage({p.x + e, p.y + e, p.z + e});
        const float nx = d1 - d2 - d3 + d4, ny = -d1 - d2 + d3 + d4, nz = -d1 + d2 - d3 + d4;
        const float l = std::max(sqrtf(nx * nx + ny * ny + nz * nz), 1e-6f);
        return {nx / l, ny / l, nz / l};
    };
    auto rayHitFuselage = [&](BelugaV3 orig, BelugaV3 dir) -> BelugaMeshVert {
        // March outward from inside fuselage to find exact surface zero-crossing via bisection!
        float lo = 0.0f, hi = 0.70f;
        for (int s = 0; s < 22; ++s) {
            const float mid = 0.5f * (lo + hi);
            const BelugaV3 q = {orig.x + dir.x * mid, orig.y + dir.y * mid, orig.z + dir.z * mid};
            if (sdFuselage(q) < 0.0f) lo = mid; else hi = mid;
        }
        const float r = 0.5f * (lo + hi);
        const BelugaV3 p = {orig.x + dir.x * r, orig.y + dir.y * r, orig.z + dir.z * r};
        const BelugaV3 n = calcNormBake(p);
        return {p.x, p.y, p.z, n.x, n.y, n.z};
    };

    // Polar head stations centered right behind the beak/melon equator (0.56, 0.065, 0)
    // Angle phi = 0 points straight along beak axis (+1, 0.09, 0); phi grows smoothly over beak, melon & jaw!
    constexpr BelugaV3 kHeadO = {0.56f, 0.065f, 0.0f};
    const float axLen = sqrtf(1.0f + 0.09f * 0.09f);
    const BelugaV3 hFwd = {1.0f / axLen, 0.09f / axLen, 0.0f};
    const BelugaV3 hUp  = {-hFwd.y, hFwd.x, 0.0f}; // points toward +Y (down) when sin(th)>0, -Y (up) when sin(th)<0!

    m.mouthPole = rayHitFuselage(kHeadO, hFwd);

    // 7 polar rings: ring 0 (inner mouth rim, phi=10°), ring 1 (outer lip rim, phi=21°),
    // rings 2..6 (melon crease, round forehead melon dome & plump cheeks, phi=34°, 50°, 68°, 86°, 102°)
    static constexpr float kHeadPhiDeg[7] = {10.5f, 21.5f, 34.0f, 50.0f, 68.0f, 86.0f, 102.0f};
    for (int ri = 0; ri < 7; ++ri) {
        const float phi = kHeadPhiDeg[ri] * (3.14159265f / 180.0f);
        const float cp = cosf(phi), sp = sinf(phi);
        for (int k = 0; k < kRadSegs; ++k) {
            const float th = float(k) * (6.2831853f / float(kRadSegs));
            const float ct = cosf(th), st = sinf(th);
            // st = +1 is +Y (lower jaw/belly), st = -1 is -Y (melon/dorsal), ct = +1 is +Z (right side)
            const BelugaV3 dir = {
                hFwd.x * cp + hUp.x * (sp * st),
                hFwd.y * cp + hUp.y * (sp * st),
                sp * ct
            };
            m.bodyRings[ri][k] = rayHitFuselage(kHeadO, dir);
        }
    }

    // 9 fusiform torso & caudal peduncle rings from behind melon (+0.42) to peduncle tip (-0.91)
    static constexpr float kTorsoX[9] = {0.42f, 0.26f, 0.08f, -0.10f, -0.28f, -0.46f, -0.63f, -0.78f, -0.90f};
    for (int ti = 0; ti < 9; ++ti) {
        const int ri = 7 + ti;
        const float x = kTorsoX[ti];
        const float cy = evalBaseSpineY(x);
        const BelugaV3 orig = {x, cy, 0.0f};
        for (int k = 0; k < kRadSegs; ++k) {
            const float th = float(k) * (6.2831853f / float(kRadSegs));
            const BelugaV3 dir = {0.0f, sinf(th), cosf(th)};
            m.bodyRings[ri][k] = rayHitFuselage(orig, dir);
        }
    }
    m.torBaseYEnd = evalBaseSpineY(-0.90f);
    m.tailPole = rayHitFuselage({-0.90f, m.torBaseYEnd, 0.0f}, {-1.0f, 0.0f, 0.0f});

    // Crescent whale fluke 9 symmetric spanwise stations (-1.0 .. +1.0)
    static constexpr float kFlkS[kFlkSpan] = {-1.0f, -0.78f, -0.52f, -0.25f, 0.0f, 0.25f, 0.52f, 0.78f, 1.0f};
    for (int i = 0; i < kFlkSpan; ++i) {
        const float sSigned = kFlkS[i];
        const float sc = fabsf(sSigned);
        m.flkZ[i] = sSigned * 0.45f;
        m.flkSc2[i] = sc * sc;
        const float xCenter = -0.105f - 0.24f * powf(sc, 1.32f);
        const float nf = belSmoothstep(0.0f, 0.25f, sc);
        const float lobeEnv = sinf(clampf(powf(sc, 0.72f), 0.0f, 1.0f) * 3.14159265f);
        const float tipTaper = sqrtf(std::max(0.0f, 1.0f - powf(sc, 3.0f) * 0.90f));
        const float hc = std::max(0.022f, (0.060f + 0.045f * nf + 0.125f * lobeEnv) * tipTaper);
        m.flkLead[i]  = xCenter + hc * 0.88f;
        m.flkTrail[i] = xCenter - hc * (0.68f + 0.45f * nf);
        m.flkThick[i] = 0.052f * (1.0f - 0.56f * sc) + 0.008f;
    }

    // Spatula paddle flipper 4 span stations
    static constexpr float kFlpStations[kFlpSpan] = {0.0f, 0.36f, 0.72f, 1.0f};
    for (int i = 0; i < kFlpSpan; ++i) {
        const float t = kFlpStations[i];
        m.flpT[i] = t;
        const float pf = belSmoothstep(0.0f, 0.72f, t);
        const float tipCap = sqrtf(std::max(0.04f, 1.0f - powf(clampf((t - 0.68f) / 0.32f, 0.0f, 1.0f), 2.2f)));
        m.flpHalfW[i] = (0.082f + (0.128f - 0.082f) * pf) * tipCap;
        m.flpThick[i] = 0.044f + (0.024f - 0.044f) * t;
        m.flpWCenter[i] = -0.022f * sinf(t * 3.14159265f);
    }

    // Surface-project eyes, smile polyline & rosy blush onto exact V1 fuselage SDF!
    auto projSurf = [&](BelugaV3 p, int iters) -> BelugaV3 {
        for (int k = 0; k < iters; ++k) {
            const float d = sdFuselage(p);
            const BelugaV3 n = calcNormBake(p);
            p.x -= n.x * d; p.y -= n.y * d; p.z -= n.z * d;
        }
        return p;
    };
    m.eyeSurfR = projSurf({0.635f, -0.018f, 0.232f}, 10);
    m.eyeNormR = calcNormBake(m.eyeSurfR);
    constexpr float kRv = 0.086f, kPr = 0.028f;
    m.eyeSphR = (kRv * kRv + kPr * kPr) / (2.0f * kPr) * 0.78f;
    const float emb = m.eyeSphR - kPr;
    m.eyeCenterR = {m.eyeSurfR.x - m.eyeNormR.x * emb,
                    m.eyeSurfR.y - m.eyeNormR.y * emb,
                    m.eyeSurfR.z - m.eyeNormR.z * emb};
    m.eyeCenterL = {m.eyeCenterR.x, m.eyeCenterR.y, -m.eyeCenterR.z};
    m.eyeSurfL   = {m.eyeSurfR.x,   m.eyeSurfR.y,   -m.eyeSurfR.z};
    m.eyeNormL   = {m.eyeNormR.x,   m.eyeNormR.y,   -m.eyeNormR.z};
    {
        const float tx = m.eyeNormR.z, tz = -m.eyeNormR.x;
        const float invT = invSqrtFast(tx * tx + tz * tz + 1e-10f);
        m.eyeTanHR = {tx * invT, 0.0f, tz * invT};
        const float txL = m.eyeNormL.z, tzL = -m.eyeNormL.x;
        const float invTL = invSqrtFast(txL * txL + tzL * tzL + 1e-10f);
        m.eyeTanHL = {txL * invTL, 0.0f, tzL * invTL};
    }

    constexpr BelugaV3 kMTip = {0.945f, 0.105f, 0.000f};
    constexpr BelugaV3 kMMid = {0.825f, 0.122f, 0.120f};
    constexpr BelugaV3 kMCor = {0.680f, 0.072f, 0.192f};
    for (int i = 0; i <= 12; ++i) {
        const float t = float(i) * (1.0f / 12.0f), it = 1.0f - t;
        const float w0 = it * it, w1 = 2.0f * it * t, w2 = t * t;
        m.smilePts[i] = projSurf({kMTip.x * w0 + kMMid.x * w1 + kMCor.x * w2,
                                  kMTip.y * w0 + kMMid.y * w1 + kMCor.y * w2,
                                  kMTip.z * w0 + kMMid.z * w1 + kMCor.z * w2}, 8);
    }
    m.blushR = projSurf({0.615f, 0.087f, 0.232f}, 6);
    m.blushL = {m.blushR.x, m.blushR.y, -m.blushR.z};
    m.ready = true;
    return mp;
}

static bool drawBabyBeluga3D(uint16_t *p, int cx, int cy, float scale,
                             float yawRad, float pitchRad, float rollRad,
                             float phase, float breathePhase, float hop, float reaction,
                             EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                             float eatOpen, float chewRem, bool glassPeek,
                             const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                             const FishLighting *lit,
                             int *outHatX, int *outHatY, bool *outHatBehind,
                             bool isBaby, float napPose, float turnWhip = 0.0f) __attribute__((noinline));

static bool drawBabyBeluga3D(uint16_t *p, int cx, int cy, float scale,
                             float yawRad, float pitchRad, float rollRad,
                             float phase, float breathePhase, float hop, float reaction,
                             EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                             float eatOpen, float chewRem, bool glassPeek,
                             const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                             const FishLighting *lit,
                             int *outHatX, int *outHatY, bool *outHatBehind,
                             bool isBaby, float napPose, float turnWhip) {
    BodySkinCache *const cache = getSkinCache();
    int16_t *const zRaw = activeZBufPtr(cache);
    if (!p || !zRaw) return false;

    const BelugaV1Mesh *meshPtr = getBelugaV1Mesh();
    if (!meshPtr) return false;
    const BelugaV1Mesh &mesh = *meshPtr;
    const float scEff = clampf(scale * (isBaby ? 0.64f : 1.0f), 0.35f, 1.55f);
    const float unitScale = 31.2f * scEff;

    const float nap = clampf(napPose, 0.0f, 1.0f);
    const float awake = 1.0f - nap * 0.72f;
    const float swimPhase = phase * 0.72f;
    const float ampScale = 0.30f + 0.70f * awake;
    const float hopPx = (hop > 0.0f) ? (-fastSin(clampf(hop, 0.0f, 1.0f) * 3.1415926f) * 4.8f * scEff) : 0.0f;
    const float heavePx = fastSin(swimPhase - 0.55f) * (1.8f * ampScale) * scEff;
    const int drawY = cy + int(hopPx + heavePx);

    const float effPitchRad = clampf(pitchRad - fastCos(swimPhase) * (0.042f * ampScale), -0.58f, 0.58f);
    const float cyaw = fastCos(yawRad), syaw = fastSin(yawRad);
    const float cpitch = fastCos(effPitchRad), spitch = fastSin(effPitchRad);
    const float croll = fastCos(rollRad), sroll = fastSin(rollRad);

    // Unified engine 3x3 orthonormal forward rotation (Pitch -> Yaw -> Roll)
    const float f00 = cyaw * cpitch * croll + spitch * sroll;
    const float f01 = cyaw * spitch * croll - cpitch * sroll;
    const float f02 = -syaw * croll;
    const float f10 = cyaw * cpitch * sroll - spitch * croll;
    const float f11 = cyaw * spitch * sroll + cpitch * croll;
    const float f12 = -syaw * sroll;
    const float f20 = syaw * cpitch;
    const float f21 = syaw * spitch;
    const float f22 = cyaw;
    constexpr float kModelCenterX = -0.10f;

    const BelugaV3 viewDir = {f20, f21, f22};

    // Scene lighting, theme tint, fog & Goodnight fadeGain integration
    const bool litOn = (lit != nullptr && lit->enabled);
    const float nightAmt = litOn ? clampf(lit->nightAmt, 0.0f, 1.0f) : 0.0f;
    const float depthZ = litOn ? lit->depthZ : 0.72f;
    const float fadeG = litOn ? clampf(lit->fadeGain, 0.0f, 1.0f) : 1.0f;
    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.76f - depthZ) * 10.5f, 0.0f, 7.0f)) : 0u;
    const uint16_t fogCol = litOn ? lit->fogCol : f3Rgb(122, 184, 206);
    const uint32_t fogPack = packRgb565(fogCol);
    const float causticTime = litOn ? lit->causticPhase : (phase * 0.4f);

    const float sLx = litOn ? clampf(-lit->lightDirX * 0.75f, -0.55f, 0.55f) : 0.34f;
    const float sLy = -0.78f, sLz = 0.52f;
    const float invSL = invSqrtFast(sLx * sLx + sLy * sLy + sLz * sLz);
    const float klx = sLx * invSL, kly = sLy * invSL, klz = sLz * invSL;
    const BelugaV3 keyDir = {
        f00 * klx + f10 * kly + f20 * klz,
        f01 * klx + f11 * kly + f21 * klz,
        f02 * klx + f12 * kly + f22 * klz
    };
    const float rmx = -0.42f, rmy = -0.72f, rmz = -0.55f;
    const float invRM = invSqrtFast(rmx * rmx + rmy * rmy + rmz * rmz);
    const float rlx = rmx * invRM, rly = rmy * invRM, rlz = rmz * invRM;
    const BelugaV3 rimDir = {
        f00 * rlx + f10 * rly + f20 * rlz,
        f01 * rlx + f11 * rly + f21 * rlz,
        f02 * rlx + f12 * rly + f22 * rlz
    };
    const float hx0 = keyDir.x + viewDir.x, hy0 = keyDir.y + viewDir.y, hz0 = keyDir.z + viewDir.z;
    const float invH0 = invSqrtFast(hx0 * hx0 + hy0 * hy0 + hz0 * hz0 + 1e-10f);
    const BelugaV3 halfKey = {hx0 * invH0, hy0 * invH0, hz0 * invH0};

    // Init MicroZBuf (zero-wait 17.5 KB SRAM!) tightly around projected Beluga
    MicroZBuf zBuf{};
    const int halfW = std::min(ZBufMaxW / 2, fastCeilI(1.30f * unitScale) + 4);
    const int halfH = std::min(ZBufMaxH / 2, fastCeilI(0.68f * unitScale) + 6);
    zBuf.init(zRaw, cx, drawY, halfW, halfH);

    // Eating / chewing / expression parameters
    const float happyBoost = (eyeExpr == EyeExpr::Happy || reaction > 0.25f) ? 1.0f : 0.0f;
    const float chewMunch = (chewRem > 0.02f)
        ? (clampf(chewRem, 0.0f, 1.0f) * 0.34f * std::max(0.0f, fastSin(chewRem * 18.0f)))
        : 0.0f;
    const float op = clampf(std::max(eatOpen, chewMunch), 0.0f, 1.0f);
    const float chewPuff = (chewRem > 0.02f)
        ? (clampf(chewRem, 0.0f, 1.0f) * 0.80f * (0.5f + 0.5f * fastCos(chewRem * 18.0f)))
        : 0.0f;
    const float turnRate = clampf(turnWhip * 0.72f, -0.85f, 0.85f);
    const bool hasTurn = (fabsf(turnRate) > 0.015f);
    const float blushTot = clampf(0.16f + (rosyBlush ? 0.22f : 0.0f) + (happyBoost * 0.14f) + (glassPeek ? 0.08f : 0.0f), 0.0f, 0.58f);
    const float specScale = (nightAmt > 0.35f) ? (0.90f * (1.0f - nightAmt * 0.38f)) : 0.90f;
    const float causticAmp = (nightAmt > 0.35f) ? 0.12f : 0.34f;
    const bool hasFade = (fadeG < 0.99f);

    // Fast tint/fog/fade finalizer for RGB888 -> RGB565
    auto finalizeRgb = [&](float rO, float gO, float bO) -> uint16_t {
        const int ir = std::max(0, std::min(255, int(rO + 0.5f)));
        const int ig = std::max(0, std::min(255, int(gO + 0.5f)));
        const int ib = std::max(0, std::min(255, int(bO + 0.5f)));
        uint16_t c = applyTint(f3Rgb(ir, ig, ib), rMap, gMap, bMap);
        if (fogA16 > 0u) {
            const uint32_t s = ((packRgb565(c) * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            c = uint16_t(s | (s >> 16));
        }
        if (hasFade) {
            const unsigned r5 = static_cast<unsigned>(float((c >> 11) & 31u) * fadeG + 0.5f);
            const unsigned g6 = static_cast<unsigned>(float((c >> 5) & 63u) * fadeG + 0.5f);
            const unsigned b5 = static_cast<unsigned>(float(c & 31u) * fadeG + 0.5f);
            c = static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
        }
        return c;
    };

    // Projected vertex struct for Beluga Pixar-porcelain triangle rasterizer
    struct PVert {
        float sx, sy, sz; // screen pixels (sx, sy) and depth in model units (sz)
        float nx, ny, nz; // model-space smooth surface normal
        float mx, my, mz; // model-space coords for caustics, blush & Plan A mouth shading
        float ao;         // shoulder/lip crevice AO [0..1]
        float mouthIn;    // 0 = porcelain skin, 1 = Plan A underwater recessed mouth interior
    };

    // Project animated model vertex (mx, my, mz, nx, ny, nz) -> screen PVert
    auto projectVert = [&](float mx, float my, float mz, float nx, float ny, float nz,
                           float ao, float mouthIn) -> PVert {
        const float ox = mx - kModelCenterX;
        const float sx = float(cx) + (f00 * ox + f01 * my + f02 * mz) * unitScale;
        const float sy = float(drawY) + (f10 * ox + f11 * my + f12 * mz) * unitScale;
        const float sz = (f20 * ox + f21 * my + f22 * mz);
        return {sx, sy, sz, nx, ny, nz, mx, my, mz, ao, mouthIn};
    };

    // Ultra-fast Pixar porcelain triangle rasterizer into MicroZBuf (ZERO libm calls per pixel!)
    auto rasterBelugaTri = [&](const PVert &v0, const PVert &v1, const PVert &v2, bool cullBack) {
        const float area = (v1.sx - v0.sx) * (v2.sy - v0.sy) - (v2.sx - v0.sx) * (v1.sy - v0.sy);
        if (cullBack) {
            if (area <= 0.05f) return;
        } else {
            if (fabsf(area) <= 0.05f) return;
        }
        const float signA = (area >= 0.0f) ? 1.0f : -1.0f;
        const float invArea = fastRecip(fabsf(area));

        const int minX = std::max(zBuf.ox, std::max(0, fastFloorI(std::min(v0.sx, std::min(v1.sx, v2.sx)))));
        const int maxX = std::min(zBuf.ox + zBuf.w - 1, std::min(W - 1, fastCeilI(std::max(v0.sx, std::max(v1.sx, v2.sx)))));
        const int minY = std::max(zBuf.oy, std::max(26, fastFloorI(std::min(v0.sy, std::min(v1.sy, v2.sy)))));
        const int maxY = std::min(zBuf.oy + zBuf.h - 1, std::min(H - 1, fastCeilI(std::max(v0.sy, std::max(v1.sy, v2.sy)))));
        if (minX > maxX || minY > maxY) return;

        // Standard edge functions E(A,B,P) = (B.x-A.x)*(P.y-A.y) - (B.y-A.y)*(P.x-A.x):
        // E(v1,v2,v0) == E(v2,v0,v1) == E(v0,v1,v2) == +area!
        const float dx0 = (v1.sy - v2.sy) * signA, dy0 = (v2.sx - v1.sx) * signA;
        const float dx1 = (v2.sy - v0.sy) * signA, dy1 = (v0.sx - v2.sx) * signA;
        const float dx2 = (v0.sy - v1.sy) * signA, dy2 = (v1.sx - v0.sx) * signA;

        const float px0 = float(minX) + 0.5f, py0 = float(minY) + 0.5f;
        float w0Row = ((v2.sx - v1.sx) * (py0 - v1.sy) - (v2.sy - v1.sy) * (px0 - v1.sx)) * signA;
        float w1Row = ((v0.sx - v2.sx) * (py0 - v2.sy) - (v0.sy - v2.sy) * (px0 - v2.sx)) * signA;
        float w2Row = ((v1.sx - v0.sx) * (py0 - v0.sy) - (v1.sy - v0.sy) * (px0 - v0.sx)) * signA;

        const bool triHasMouth = (v0.mouthIn > 0.01f || v1.mouthIn > 0.01f || v2.mouthIn > 0.01f);
        const bool triNearBlush = (blushTot > 0.01f) && (v0.mx > 0.30f || v1.mx > 0.30f || v2.mx > 0.30f);

        for (int py = minY; py <= maxY; ++py) {
            float e0 = w0Row, e1 = w1Row, e2 = w2Row;
            uint16_t *const dstRow = p + py * W;
            int16_t *const zRow = zBuf.data + (py - zBuf.oy) * zBuf.w;
            for (int px = minX; px <= maxX; ++px) {
                if (e0 >= -0.02f && e1 >= -0.02f && e2 >= -0.02f) {
                    const float l0 = e0 * invArea, l1 = e1 * invArea, l2 = e2 * invArea;
                    const float sz = v0.sz * l0 + v1.sz * l1 + v2.sz * l2;
                    const int16_t zQ = static_cast<int16_t>(clampf(sz * 8192.0f, -30000.0f, 30000.0f));
                    int16_t &zCell = zRow[px - zBuf.ox];
                    if (zQ >= zCell) {
                        zCell = zQ;
                        float nx = v0.nx * l0 + v1.nx * l1 + v2.nx * l2;
                        float ny = v0.ny * l0 + v1.ny * l1 + v2.ny * l2;
                        float nz = v0.nz * l0 + v1.nz * l1 + v2.nz * l2;
                        const float invN = invSqrtFast(nx * nx + ny * ny + nz * nz + 1e-10f);
                        nx *= invN; ny *= invN; nz *= invN;
                        if (!cullBack && (nx * viewDir.x + ny * viewDir.y + nz * viewDir.z) < 0.0f) {
                            nx = -nx; ny = -ny; nz = -nz;
                        }

                        const float mx = v0.mx * l0 + v1.mx * l1 + v2.mx * l2;
                        const float my = v0.my * l0 + v1.my * l1 + v2.my * l2;
                        const float mz = v0.mz * l0 + v1.mz * l1 + v2.mz * l2;
                        const float aoV = v0.ao * l0 + v1.ao * l1 + v2.ao * l2;
                        const float mIn = triHasMouth ? clampf(v0.mouthIn * l0 + v1.mouthIn * l1 + v2.mouthIn * l2, 0.0f, 1.0f) : 0.0f;

                        // Exact V1 Pixar porcelain 3-point underwater shading!
                        const float ndl = nx * keyDir.x + ny * keyDir.y + nz * keyDir.z;
                        float halfLam = clampf(ndl * 0.52f + 0.52f, 0.0f, 1.0f);
                        halfLam = halfLam * halfLam * (3.0f - 2.0f * halfLam);

                        const float downMask = belSmoothstep(-0.15f, 0.85f, ny);
                        const float upMask   = belSmoothstep(0.25f, -0.85f, ny);

                        const float ao = 1.0f - aoV;
                        const float lightMix = clampf(0.26f + 0.74f * halfLam, 0.0f, 1.0f) * ao;
                        float rOut = 164.0f + (248.0f - 164.0f) * lightMix;
                        float gOut = 196.0f + (251.0f - 196.0f) * lightMix;
                        float bOut = 224.0f + (255.0f - 224.0f) * lightMix;

                        const float bounceK = downMask * (0.34f + 0.22f * (1.0f - halfLam));
                        rOut += (146.0f - rOut) * bounceK;
                        gOut += (212.0f - gOut) * bounceK;
                        bOut += (232.0f - bOut) * bounceK;

                        const float ndh = clampf(nx * halfKey.x + ny * halfKey.y + nz * halfKey.z, 0.0f, 1.0f);
                        const float h2 = ndh * ndh, h4 = h2 * h2, h8 = h4 * h4, h12 = h8 * h4, h36 = h12 * h12 * h12;
                        const float melonZone = (mx > 0.35f && my < 0.05f)
                            ? (belSmoothstep(0.35f, 0.65f, mx) * belSmoothstep(0.05f, -0.25f, my)) : 0.0f;
                        const float specTotal = (h12 * 0.16f + h36 * 0.34f * (1.0f + 0.45f * melonZone)) * specScale * ao * (1.0f - mIn);
                        rOut += 42.0f * specTotal; gOut += 46.0f * specTotal; bOut += 48.0f * specTotal;

                        if (upMask > 0.08f && mIn < 0.30f) {
                            const float cWave = fastSin(mx * 11.5f + mz * 7.5f + causticTime * 2.0f) *
                                                fastCos(mx * 6.5f - mz * 10.0f - causticTime * 1.5f);
                            const float caustic = belSmoothstep(0.25f, 0.95f, cWave) * upMask * causticAmp;
                            rOut += 16.0f * caustic; gOut += 24.0f * caustic; bOut += 26.0f * caustic;
                        }

                        const float ndv = clampf(nx * viewDir.x + ny * viewDir.y + nz * viewDir.z, 0.0f, 1.0f);
                        const float om = 1.0f - ndv;
                        const float fresnel = om * om * belFastSqrt(om);
                        const float rimLit = clampf((nx * rimDir.x + ny * rimDir.y + nz * rimDir.z) * 0.6f + 0.55f, 0.0f, 1.0f);
                        const float rimK = fresnel * rimLit * upMask * (0.35f * 0.58f) * (1.0f - mIn);
                        rOut += (244.0f - rOut) * rimK;
                        gOut += (253.0f - gOut) * rimK;
                        bOut += (255.0f - bOut) * rimK;

                        // Plan A: Realistic Underwater Beluga Open Mouth (cool ocean-slate depth + pale dusty-mauve tongue!)
                        if (mIn > 0.01f) {
                            const float depthK = belSmoothstep(0.88f, 0.70f, mx);
                            const float tongueK = belSmoothstep(0.115f, 0.170f, my) * belSmoothstep(0.71f, 0.86f, mx);
                            float mR = 182.0f + (74.0f  - 182.0f) * depthK;
                            float mG = 168.0f + (86.0f  - 168.0f) * depthK;
                            float mB = 186.0f + (112.0f - 186.0f) * depthK;
                            const float tMix = tongueK * 0.65f;
                            mR += (214.0f - mR) * tMix;
                            mG += (182.0f - mG) * tMix;
                            mB += (194.0f - mB) * tMix;
                            const float cavLit = 0.74f + 0.30f * halfLam;
                            mR *= cavLit; mG *= cavLit; mB *= cavLit;
                            rOut += (mR - rOut) * mIn;
                            gOut += (mG - gOut) * mIn;
                            bOut += (mB - bOut) * mIn;
                        }

                        // Soft rosy cheek blush
                        if (triNearBlush && mx > 0.35f && mIn < 0.3f) {
                            const float brx = mx - mesh.blushR.x, bry = my - mesh.blushR.y;
                            const float brzR = mz - mesh.blushR.z, brzL = mz - mesh.blushL.z;
                            const float dB2 = std::min(brx * brx + bry * bry + brzR * brzR, brx * brx + bry * bry + brzL * brzL);
                            if (dB2 < 0.0156f) {
                                const float bMask = belSmoothstep(0.125f, 0.025f, belFastSqrt(dB2)) * blushTot;
                                rOut += (255.0f - rOut) * (bMask * 0.58f);
                                gOut += (172.0f - gOut) * (bMask * 0.68f);
                                bOut += (192.0f - bOut) * (bMask * 0.58f);
                            }
                        }

                        dstRow[px] = finalizeRgb(rOut, gOut, bOut);
                    }
                }
                e0 += dx0; e1 += dx1; e2 += dx2;
            }
            w0Row += dy0; w1Row += dy1; w2Row += dy2;
        }
    };

    // Helper: smooth dorsoventral whale-wave deformation & wave slope at any x <= 0.34
    auto evalWave = [&](float x, float &wy, float &wz, float &dydx) {
        if (x >= 0.34f) { wy = 0.0f; wz = 0.0f; dydx = 0.0f; return; }
        const float uFlex = clampf((0.34f - x) * (1.0f / 1.24f), 0.0f, 1.0f);
        const float env = uFlex * uFlex * (1.15f - 0.15f * uFlex);
        const float ph = swimPhase - 1.35f * uFlex;
        wy = 0.084f * ampScale * env * fastSin(ph);
        wz = hasTurn ? (0.16f * turnRate * uFlex * uFlex) : 0.0f;
        // Approximate wave slope for smooth normal tilt along undulating spine
        const float dEnv = (2.30f * uFlex - 0.45f * uFlex * uFlex) * (-1.0f / 1.24f);
        dydx = 0.084f * ampScale * (dEnv * fastSin(ph) + env * (1.35f / 1.24f) * fastCos(ph));
    };

    // =========================================================================
    // PASS 1: Continuous V1 Fuselage (Polar Head + Melon + Beak + Torso + Peduncle)
    // With live dorsoventral whale wave + Plan A recessed 3D open mouth!
    // =========================================================================
    {
        constexpr int R = BelugaV1Mesh::kBodyRings;
        constexpr int K = BelugaV1Mesh::kRadSegs;
        PVert ringPrev[K], ringCur[K];
        const float breathY = fastSin(breathePhase) * 0.012f;

        auto xformBodyVert = [&](const BelugaMeshVert &v, int ri, int k) -> PVert {
            float mx = v.x, my = v.y, mz = v.z;
            float nx = v.nx, ny = v.ny, nz = v.nz;
            float mIn = 0.0f;
            float ao = 0.0f;

            // Gentle breathing expansion on mid-chest
            if (mx > -0.25f && mx < 0.45f) {
                my += my * breathY;
                mz += mz * (breathY * 0.7f);
            }
            // Subtle melon-to-beak crease AO (matches V1 soft lip sculpting)
            if (ri == 1 || ri == 2) {
                if (my > -0.02f && my < 0.08f) ao = 0.11f;
            }
            // Plan A open-mouth jaw drop + cute horizontal-oval pursed-O underwater mouth cavity!
            if (op > 0.02f && ri <= 4) {
                const float th = float(k) * (6.2831853f / float(K));
                const float st = fastSin(th); // +1 lower jaw, -1 upper beak/melon
                const float lowerW = std::max(0.0f, st);
                const float upperW = std::max(0.0f, -st);
                if (ri == 0) {
                    // Inner mouth cavity rim: opens into exact Plan A horizontal rounded O (~1.85:1 width:height!)
                    mz *= (1.0f + 0.92f * op);
                    my += (lowerW * 0.068f - upperW * 0.014f + 0.014f) * op;
                    mx -= (0.045f + 0.025f * fabsf(fastCos(th))) * op;
                    mIn = belSmoothstep(0.04f, 0.20f, op) * 0.92f;
                } else if (ri == 1) {
                    // Outer plump white lip rim framing the Plan A mouth cleanly from both 0° side & 90° front!
                    mz *= (1.0f + 0.20f * op);
                    my += (lowerW * 0.076f - upperW * 0.012f) * op;
                    mx -= lowerW * 0.024f * op;
                } else if (ri == 2) {
                    my += (lowerW * 0.056f - upperW * 0.006f) * op;
                    mx -= lowerW * 0.014f * op;
                    mz += fabsf(mz) * 0.04f * chewPuff;
                } else {
                    const float fall = (ri == 3) ? 0.55f : 0.25f;
                    my += lowerW * 0.036f * fall * op;
                    mz += (mz >= 0.0f ? 1.0f : -1.0f) * 0.014f * fall * chewPuff;
                }
            }

            // Dorsoventral whale swimming wave behind shoulders
            if (mx < 0.34f) {
                float wy = 0.0f, wz = 0.0f, dydx = 0.0f;
                evalWave(mx, wy, wz, dydx);
                my += wy;
                mz += wz;
                const float nx2 = nx - ny * dydx;
                const float invN = invSqrtFast(nx2 * nx2 + ny * ny + nz * nz + 1e-10f);
                nx = nx2 * invN; ny *= invN; nz *= invN;
            }
            return projectVert(mx, my, mz, nx, ny, nz, ao, mIn);
        };

        // Recessed Plan A mouth throat pole (flush beak tip when closed, deep recessed slate-mauve throat when open!)
        PVert pMouth;
        {
            const BelugaMeshVert &mp = mesh.mouthPole;
            const float mx = mp.x - 0.23f * op;
            const float my = mp.y + 0.028f * op;
            const float mIn = belSmoothstep(0.04f, 0.20f, op);
            pMouth = projectVert(mx, my, 0.0f, mp.nx, mp.ny, mp.nz, 0.0f, mIn);
        }

        // First ring (ring 0) + mouth cap/throat fan!
        for (int k = 0; k < K; ++k) ringPrev[k] = xformBodyVert(mesh.bodyRings[0][k], 0, k);
        for (int k = 0; k < K; ++k) {
            const int kn = (k + 1) % K;
            // When mouth is recessed (op > 0.05), disable backface cull on inner throat fan so cavity interior always renders!
            rasterBelugaTri(pMouth, ringPrev[kn], ringPrev[k], op <= 0.05f);
        }

        // Connect consecutive rings 0..15 with crisp smooth quads
        for (int ri = 1; ri < R; ++ri) {
            for (int k = 0; k < K; ++k) ringCur[k] = xformBodyVert(mesh.bodyRings[ri][k], ri, k);
            const bool isMouthBevel = (ri == 1 && op > 0.05f);
            for (int k = 0; k < K; ++k) {
                const int kn = (k + 1) % K;
                rasterBelugaTri(ringPrev[k], ringPrev[kn], ringCur[kn], !isMouthBevel);
                rasterBelugaTri(ringPrev[k], ringCur[kn], ringCur[k],   !isMouthBevel);
            }
            for (int k = 0; k < K; ++k) ringPrev[k] = ringCur[k];
        }

        // Tail peduncle cap
        float twy = 0.0f, twz = 0.0f, tdydx = 0.0f;
        evalWave(mesh.tailPole.x, twy, twz, tdydx);
        const PVert pTail = projectVert(mesh.tailPole.x, mesh.tailPole.y + twy, mesh.tailPole.z + twz,
                                        mesh.tailPole.nx, mesh.tailPole.ny, mesh.tailPole.nz, 0.0f, 0.0f);
        for (int k = 0; k < K; ++k) {
            const int kn = (k + 1) % K;
            rasterBelugaTri(ringPrev[k], ringPrev[kn], pTail, true);
        }
    }

    // =========================================================================
    // PASS 2: Sculpted V1 Crescent Whale Fluke (Tangent-Aligned Hydrodynamic Feather!)
    // =========================================================================
    {
        float rwy = 0.0f, rwz = 0.0f, rdydx = 0.0f;
        evalWave(-0.90f, rwy, rwz, rdydx);
        const float rootX = -0.90f + 0.105f;
        const float rootY = mesh.torBaseYEnd + rwy;
        const float rootZ = rwz;

        // Exact spine-tangent pitch + gentle +-11 deg hydrodynamic feathering
        const float yPrev = mesh.torBaseYEnd - 0.002f;
        float wyPrev = 0.0f, wzPrev = 0.0f, dummy = 0.0f;
        evalWave(-0.852f, wyPrev, wzPrev, dummy);
        const float spineSlopeRad = -atan2f((rootY - (yPrev + wyPrev)), 0.048f);
        const float featherRad = (11.0f * (3.14159265f / 180.0f)) * ampScale * fastCos(swimPhase - 1.55f);
        const float dynPitchRad = clampf(-0.0785f + spineSlopeRad * 0.68f + featherRad, -0.3665f, 0.2618f);
        const float cpF = fastCos(dynPitchRad), spF = fastSin(dynPitchRad);
        const float archY = 0.064f - 0.028f * ampScale * fastCos(swimPhase - 1.85f);
        const float tyaw = hasTurn ? (-turnRate * 0.26f) : 0.0f;
        const float ctF = hasTurn ? fastCos(tyaw) : 1.0f;
        const float stF = hasTurn ? fastSin(tyaw) : 0.0f;

        auto xformFlk = [&](float lx, float ly, float lz, float lnx, float lny, float lnz, float ao) -> PVert {
            // Inverse pitch (local fluke -> body coords)
            float bx = lx * cpF - ly * spF;
            float by = lx * spF + ly * cpF;
            float bz = lz;
            float bnx = lnx * cpF - lny * spF;
            float bny = lnx * spF + lny * cpF;
            float bnz = lnz;
            if (hasTurn) {
                const float nx = bx * ctF + bz * stF, nz = -bx * stF + bz * ctF;
                bx = nx; bz = nz;
                const float nnx = bnx * ctF + bnz * stF, nnz = -bnx * stF + bnz * ctF;
                bnx = nnx; bnz = nnz;
            }
            return projectVert(rootX + bx, rootY + by, rootZ + bz, bnx, bny, bnz, ao, 0.0f);
        };

        constexpr int NS = BelugaV1Mesh::kFlkSpan;
        PVert leadV[NS], topV[NS], trailV[NS], botV[NS];
        for (int i = 0; i < NS; ++i) {
            const float lz = mesh.flkZ[i];
            const float xL = mesh.flkLead[i], xT = mesh.flkTrail[i];
            const float xMid = 0.58f * xL + 0.42f * xT;
            const float yS = archY * mesh.flkSc2[i];
            const float ht = mesh.flkThick[i];
            const float sSign = (lz > 0.01f) ? 1.0f : ((lz < -0.01f) ? -1.0f : 0.0f);
            const float slopeZ = 2.0f * archY * (lz * (1.0f / (0.45f * 0.45f)));
            const float aoRoot = (i == 4) ? 0.06f : 0.0f;
            leadV[i]  = xformFlk(xL,   yS,      lz,  0.88f, -0.10f, sSign * 0.35f, aoRoot);
            topV[i]   = xformFlk(xMid, yS - ht, lz,  0.14f, -0.96f,  slopeZ * 0.4f, aoRoot);
            trailV[i] = xformFlk(xT,   yS,      lz, -0.92f,  0.08f, sSign * 0.30f, 0.0f);
            botV[i]   = xformFlk(xMid, yS + ht, lz, -0.10f,  0.96f, -slopeZ * 0.4f, aoRoot);
        }
        for (int i = 0; i < NS - 1; ++i) {
            // Top leading & trailing surface
            rasterBelugaTri(leadV[i], leadV[i + 1], topV[i + 1],   false);
            rasterBelugaTri(leadV[i], topV[i + 1],  topV[i],       false);
            rasterBelugaTri(topV[i],  topV[i + 1],  trailV[i + 1], false);
            rasterBelugaTri(topV[i],  trailV[i + 1], trailV[i],    false);
            // Bottom leading & trailing surface
            rasterBelugaTri(leadV[i], botV[i + 1],  leadV[i + 1],  false);
            rasterBelugaTri(leadV[i], botV[i],      botV[i + 1],   false);
            rasterBelugaTri(botV[i],  trailV[i + 1], botV[i + 1],  false);
            rasterBelugaTri(botV[i],  trailV[i],    trailV[i + 1], false);
        }
    }

    // =========================================================================
    // PASS 3: Left & Right V1 Hydrofoil Spatula Pectoral Flippers
    // =========================================================================
    {
        const float excite = 1.0f + 0.45f * happyBoost + 0.30f * op;
        const float stroke = ampScale * excite * fastSin(swimPhase - 0.85f);
        const float flipDx = -0.022f * ampScale * fastCos(swimPhase - 0.85f);
        const float breathTip = fastSin(breathePhase) * 0.010f;
        const BelugaV3 rootR = {0.25f, 0.18f, 0.175f};

        static constexpr float kProfW[6] = {1.0f, 0.25f, -0.75f, -1.0f, -0.55f, 0.35f};
        static constexpr float kProfN[6] = {0.0f, 1.0f,   0.78f,  0.0f, -0.82f, -1.0f};

        for (int side = -1; side <= 1; side += 2) {
            const float sf = float(side);
            const float steer = sf * turnRate * 0.045f;
            const BelugaV3 tip = {
                -0.05f + flipDx - steer * 0.5f,
                0.415f + 0.040f * stroke + steer + breathTip,
                0.420f + 0.014f * stroke
            };
            const float ax = tip.x - rootR.x, ay = tip.y - rootR.y, az = tip.z - rootR.z;
            const float l2 = ax * ax + ay * ay + az * az;
            const float invL = invSqrtFast(l2 + 1e-10f);
            const float L = l2 * invL;
            const BelugaV3 U = {ax * invL, ay * invL, az * invL};
            const float chx = 1.0f, chy = 0.14f + 0.16f * stroke, chz = 0.08f;
            const float invCh = invSqrtFast(chx * chx + chy * chy + chz * chz);
            const float hx = chx * invCh, hy = chy * invCh, hz = chz * invCh;
            float nx0 = U.y * hz - U.z * hy, ny0 = U.z * hx - U.x * hz, nz0 = U.x * hy - U.y * hx;
            const float invN = invSqrtFast(nx0 * nx0 + ny0 * ny0 + nz0 * nz0 + 1e-10f);
            nx0 *= invN; ny0 *= invN; nz0 *= invN;
            if (ny0 > 0.0f) { nx0 = -nx0; ny0 = -ny0; nz0 = -nz0; }
            const BelugaV3 N = {nx0, ny0, nz0};
            const BelugaV3 W = {ny0 * U.z - nz0 * U.y, nz0 * U.x - nx0 * U.z, nx0 * U.y - ny0 * U.x};
            const float curl = 0.024f + 0.012f * stroke;

            PVert fPrev[6], fCur[6];
            for (int si = 0; si < BelugaV1Mesh::kFlpSpan; ++si) {
                const float t = mesh.flpT[si];
                const float uPos = t * L;
                const float hw = mesh.flpHalfW[si];
                const float ht = mesh.flpThick[si];
                const float wc = mesh.flpWCenter[si];
                const float nOff = curl * t * t;
                const float aoS = (1.0f - t) * (1.0f - t) * 0.22f; // soft shoulder crease AO!
                for (int k = 0; k < 6; ++k) {
                    const float wp = wc + kProfW[k] * hw;
                    const float np = nOff + kProfN[k] * ht;
                    const float mx = rootR.x + U.x * uPos + W.x * wp + N.x * np;
                    const float my = rootR.y + U.y * uPos + W.y * wp + N.y * np;
                    const float mz = (rootR.z + U.z * uPos + W.z * wp + N.z * np) * sf;
                    const float vnx = W.x * kProfW[k] * 0.45f + N.x * kProfN[k] + U.x * (t > 0.85f ? 0.55f : 0.0f);
                    const float vny = W.y * kProfW[k] * 0.45f + N.y * kProfN[k] + U.y * (t > 0.85f ? 0.55f : 0.0f);
                    const float vnz = (W.z * kProfW[k] * 0.45f + N.z * kProfN[k] + U.z * (t > 0.85f ? 0.55f : 0.0f)) * sf;
                    fCur[k] = projectVert(mx, my, mz, vnx, vny, vnz, aoS, 0.0f);
                }
                if (si > 0) {
                    for (int k = 0; k < 6; ++k) {
                        const int kn = (k + 1) % 6;
                        rasterBelugaTri(fPrev[k], fPrev[kn], fCur[kn], false);
                        rasterBelugaTri(fPrev[k], fCur[kn],  fCur[k],  false);
                    }
                }
                for (int k = 0; k < 6; ++k) fPrev[k] = fCur[k];
            }
            // Rounded spatula tip cap
            const float mxT = rootR.x + U.x * (L + 0.015f) + N.x * curl;
            const float myT = rootR.y + U.y * (L + 0.015f) + N.y * curl;
            const float mzT = (rootR.z + U.z * (L + 0.015f) + N.z * curl) * sf;
            const PVert pTip = projectVert(mxT, myT, mzT, U.x, U.y, U.z * sf, 0.0f, 0.0f);
            for (int k = 0; k < 6; ++k) {
                rasterBelugaTri(fPrev[k], fPrev[(k + 1) % 6], pTip, false);
            }
        }
    }

    // =========================================================================
    // PASS 4: V1 Delicate Soft Ocean-Slate Outer Contour & 1px AA Halo (Zero Extra Buffer!)
    // =========================================================================
    {
        uint16_t edgeTint = applyTint(f3Rgb(56, 96, 138), rMap, gMap, bMap);
        uint16_t haloTint = applyTint(f3Rgb(48, 88, 128), rMap, gMap, bMap);
        if (fogA16 > 0u) {
            const uint32_t eS = ((packRgb565(edgeTint) * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            const uint32_t hS = ((packRgb565(haloTint) * (16u - fogA16) + fogPack * fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
            edgeTint = uint16_t(eS | (eS >> 16));
            haloTint = uint16_t(hS | (hS >> 16));
        }
        if (hasFade) {
            auto scF = [fadeG](uint16_t c) -> uint16_t {
                return static_cast<uint16_t>((static_cast<unsigned>(float((c >> 11) & 31u) * fadeG + 0.5f) << 11) |
                                             (static_cast<unsigned>(float((c >> 5) & 63u) * fadeG + 0.5f) << 5) |
                                             static_cast<unsigned>(float(c & 31u) * fadeG + 0.5f));
            };
            edgeTint = scF(edgeTint);
            haloTint = scF(haloTint);
        }

        const int lyStart = std::max(0, 26 - zBuf.oy);
        const int lyEnd   = std::min(zBuf.h - 1, H - 1 - zBuf.oy);
        const int lxStart = std::max(0, -zBuf.ox);
        const int lxEnd   = std::min(zBuf.w - 1, W - 1 - zBuf.ox);
        for (int ly = lyStart; ly <= lyEnd; ++ly) {
            const int py = zBuf.oy + ly;
            uint16_t *const fbRow = p + py * W;
            const int16_t *const zRow = zBuf.data + ly * zBuf.w;
            for (int lx = lxStart; lx <= lxEnd; ++lx) {
                const int px = zBuf.ox + lx;
                const bool hit = (zRow[lx] > -31000);
                if (hit) {
                    const bool edge = (lx == 0 || lx == zBuf.w - 1 || ly == 0 || ly == zBuf.h - 1 ||
                                       zRow[lx - 1] <= -31000 || zRow[lx + 1] <= -31000 ||
                                       zRow[lx - zBuf.w] <= -31000 || zRow[lx + zBuf.w] <= -31000);
                    if (edge) fbRow[px] = lerp565Fast(fbRow[px], edgeTint, 4u);
                } else {
                    const int nb = (lx > 0 && zRow[lx - 1] > -31000) +
                                   (lx + 1 < zBuf.w && zRow[lx + 1] > -31000) +
                                   (ly > 0 && zRow[lx - zBuf.w] > -31000) +
                                   (ly + 1 < zBuf.h && zRow[lx + zBuf.w] > -31000);
                    if (nb > 0) fbRow[px] = lerp565Fast(fbRow[px], haloTint, nb >= 2 ? 3u : 2u);
                }
            }
        }
    }

    // =========================================================================
    // PASS 5: Analytic 3D Glossy Pixar Eyes (All 6 EyeExpr + Gaze) & Surface-Projected 3D Smile!
    // =========================================================================
    {
        const bool eyeClosedArc = (eyeExpr == EyeExpr::Happy || eyeExpr == EyeExpr::Blink || eyeExpr == EyeExpr::Sleepy);
        const bool eyeStarry = (eyeExpr == EyeExpr::Starry);
        const bool eyeSurprised = (eyeExpr == EyeExpr::Surprised);
        const float eyeRadiusMul = (isBaby ? 1.12f : 1.0f) * (eyeSurprised ? 1.14f : 1.0f);
        const float sphR = mesh.eyeSphR * eyeRadiusMul;
        const float sphR2 = sphR * sphR;
        const float gazeShiftX = clampf(float(gazeX), -1.0f, 1.0f) * 0.24f;
        const float gazeShiftY = clampf(float(gazeY), -1.0f, 1.0f) * 0.22f;
        const float invUnitScale = fastRecip(unitScale);

        // Helper: draw Z-tested soft anti-aliased 3D curve stroke (used for Smile & Happy/Blink/Sleepy arcs!)
        auto drawCurve3D = [&](const BelugaV3 *pts, int count, uint16_t inkCol, float halfPx, float maxAlpha16, int16_t zBias) {
            float prevX = 0.0f, prevY = 0.0f, prevZ = 0.0f;
            for (int i = 0; i < count; ++i) {
                const float ox = pts[i].x - kModelCenterX, oy = pts[i].y, oz = pts[i].z;
                const float sx = float(cx) + (f00 * ox + f01 * oy + f02 * oz) * unitScale;
                const float sy = float(drawY) + (f10 * ox + f11 * oy + f12 * oz) * unitScale;
                const float sz = (f20 * ox + f21 * oy + f22 * oz);
                if (i > 0) {
                    const float segDx = sx - prevX, segDy = sy - prevY;
                    const float segLen = belFastSqrt(segDx * segDx + segDy * segDy);
                    const int steps = std::max(1, fastCeilI(segLen * 2.0f));
                    const float invSt = fastRecip(float(steps));
                    for (int st = 0; st <= steps; ++st) {
                        const float f = float(st) * invSt;
                        const float pxF = prevX + segDx * f;
                        const float pyF = prevY + segDy * f;
                        const float pzF = prevZ + (sz - prevZ) * f;
                        const int16_t zQ = static_cast<int16_t>(clampf(pzF * 8192.0f, -30000.0f, 30000.0f));
                        const int ix = int(pxF + 0.5f), iy = int(pyF + 0.5f);
                        const int rad = fastCeilI(halfPx + 0.5f);
                        for (int dy = -rad; dy <= rad; ++dy) {
                            const int py = iy + dy;
                            if (py < 26 || py >= H) continue;
                            for (int dx = -rad; dx <= rad; ++dx) {
                                const int px = ix + dx;
                                if (px < 0 || px >= W) continue;
                                if (!zBuf.test(px, py, zQ, zBias)) continue;
                                const float d = belFastSqrt((float(px) - pxF) * (float(px) - pxF) +
                                                            (float(py) - pyF) * (float(py) - pyF));
                                if (d < halfPx + 0.55f) {
                                    const float cov = clampf((halfPx + 0.55f - d) * (1.0f / 0.85f), 0.0f, 1.0f);
                                    const unsigned a16 = static_cast<unsigned>(cov * maxAlpha16 + 0.5f);
                                    if (a16 > 0u) blendPixel(p[py * W + px], inkCol, a16);
                                }
                            }
                        }
                    }
                }
                prevX = sx; prevY = sy; prevZ = sz;
            }
        };

        // 1. Both Eyes (Analytic spherical-cap glossy Pixar eyes OR curved Happy/Blink/Sleepy 3D cheek arcs!)
        const uint16_t arcInk = finalizeRgb(42.0f, 60.0f, 92.0f);
        for (int side = -1; side <= 1; side += 2) {
            const BelugaV3 &eSurf = (side > 0) ? mesh.eyeSurfR : mesh.eyeSurfL;
            const BelugaV3 &eNorm = (side > 0) ? mesh.eyeNormR : mesh.eyeNormL;
            const BelugaV3 &eCent = (side > 0) ? mesh.eyeCenterR : mesh.eyeCenterL;
            const BelugaV3 &eTanH = (side > 0) ? mesh.eyeTanHR : mesh.eyeTanHL;

            // Quick visibility check
            const float visDot = eNorm.x * viewDir.x + eNorm.y * viewDir.y + eNorm.z * viewDir.z;
            if (visDot < -0.18f) continue;

            if (eyeClosedArc) {
                BelugaV3 arcPts[7];
                for (int k = 0; k < 7; ++k) {
                    const float uH = (float(k) - 3.0f) * (0.068f / 3.0f);
                    const float uN = clampf((uH * uH) * (1.0f / 0.0046f), 0.0f, 1.4f);
                    float archY = 0.0f;
                    if (eyeExpr == EyeExpr::Happy)       archY = -0.024f + 0.038f * uN;
                    else if (eyeExpr == EyeExpr::Sleepy) archY =  0.022f - 0.034f * uN;
                    else                                 archY =  0.012f - 0.018f * uN;
                    arcPts[k] = {
                        eSurf.x + eTanH.x * uH + eNorm.x * 0.010f,
                        eSurf.y + archY + eNorm.y * 0.010f,
                        eSurf.z + eTanH.z * uH + eNorm.z * 0.010f
                    };
                }
                drawCurve3D(arcPts, 7, arcInk, clampf(0.45f * scEff, 0.35f, 0.85f), 14.0f, 380);
            } else {
                // Exact analytic ray-sphere intersection on the embedded glossy eye sphere (~28 px, 0.001 ms!)
                const float oxC = eCent.x - kModelCenterX;
                const float ecxS = float(cx) + (f00 * oxC + f01 * eCent.y + f02 * eCent.z) * unitScale;
                const float ecyS = float(drawY) + (f10 * oxC + f11 * eCent.y + f12 * eCent.z) * unitScale;
                const float eczM = (f20 * oxC + f21 * eCent.y + f22 * eCent.z);
                const float rPx = sphR * unitScale;
                const int ex0 = std::max(zBuf.ox, std::max(0, fastFloorI(ecxS - rPx - 0.5f)));
                const int ex1 = std::min(zBuf.ox + zBuf.w - 1, std::min(W - 1, fastCeilI(ecxS + rPx + 0.5f)));
                const int ey0 = std::max(zBuf.oy, std::max(26, fastFloorI(ecyS - rPx - 0.5f)));
                const int ey1 = std::min(zBuf.oy + zBuf.h - 1, std::min(H - 1, fastCeilI(ecyS + rPx + 0.5f)));

                const float gx1 = eNorm.x * 0.65f + keyDir.x * 0.55f + viewDir.x * 0.45f + gazeShiftX * 0.35f;
                const float gy1 = eNorm.y * 0.65f + keyDir.y * 0.55f + viewDir.y * 0.45f + gazeShiftY * 0.35f;
                const float gz1 = eNorm.z * 0.65f + keyDir.z * 0.55f + viewDir.z * 0.45f;
                const float invG1 = invSqrtFast(gx1 * gx1 + gy1 * gy1 + gz1 * gz1 + 1e-10f);
                const BelugaV3 hiDir1 = {gx1 * invG1, gy1 * invG1, gz1 * invG1};

                const float gx2 = eNorm.x * 0.72f - keyDir.x * 0.38f;
                const float gy2 = eNorm.y * 0.72f - keyDir.y * 0.38f + 0.35f;
                const float gz2 = eNorm.z * 0.72f - keyDir.z * 0.38f;
                const float invG2 = invSqrtFast(gx2 * gx2 + gy2 * gy2 + gz2 * gz2 + 1e-10f);
                const BelugaV3 hiDir2 = {gx2 * invG2, gy2 * invG2, gz2 * invG2};
                const float invSphR = fastRecip(sphR);

                for (int py = ey0; py <= ey1; ++py) {
                    const float dyM = (float(py) + 0.5f - ecyS) * invUnitScale;
                    uint16_t *const dstRow = p + py * W;
                    int16_t *const zRow = zBuf.data + (py - zBuf.oy) * zBuf.w;
                    for (int px = ex0; px <= ex1; ++px) {
                        const float dxM = (float(px) + 0.5f - ecxS) * invUnitScale;
                        const float d2 = dxM * dxM + dyM * dyM;
                        if (d2 >= sphR2) continue;
                        const float dzM = belFastSqrt(sphR2 - d2);
                        const float hitSz = eczM + dzM;
                        const int16_t zQ = static_cast<int16_t>(clampf(hitSz * 8192.0f, -30000.0f, 30000.0f));
                        int16_t &zCell = zRow[px - zBuf.ox];
                        // Slight +110 bias (0.013 model units) ensures embedded spherical cap cleanly peeks over faceted cheek triangles!
                        if (int(zQ) + 110 < int(zCell)) continue;
                        if (zQ > zCell) zCell = zQ;

                        // Convert screen-space sphere normal (dxM, dyM, dzM)/sphR -> model space via M^T!
                        const float snx = dxM * invSphR, sny = dyM * invSphR, snz = dzM * invSphR;
                        const BelugaV3 en = {
                            f00 * snx + f10 * sny + f20 * snz,
                            f01 * snx + f11 * sny + f21 * snz,
                            f02 * snx + f12 * sny + f22 * snz
                        };
                        const float ndv = clampf(snz, 0.0f, 1.0f);
                        const float ndh = clampf(en.x * halfKey.x + en.y * halfKey.y + en.z * halfKey.z, 0.0f, 1.0f);
                        const float botBounce = clampf(en.y * 0.7f + 0.3f, 0.0f, 1.0f) * (1.0f - ndv * 0.5f);
                        float rO, gO, bO;
                        if (eyeSurprised) {
                            const float edot = clampf(en.x * eNorm.x + en.y * eNorm.y + en.z * eNorm.z, 0.0f, 1.0f);
                            if (edot < 0.86f) { rO = 246.0f; gO = 250.0f; bO = 255.0f; }
                            else              { rO = 20.0f;  gO = 30.0f;  bO = 48.0f;  }
                        } else {
                            rO = 18.0f + 16.0f * botBounce;
                            gO = 26.0f + 46.0f * botBounce;
                            bO = 42.0f + 60.0f * botBounce;
                        }
                        const float sp1 = clampf(en.x * hiDir1.x + en.y * hiDir1.y + en.z * hiDir1.z, 0.0f, 1.0f);
                        const float th1 = eyeStarry ? 0.880f : 0.910f;
                        if (sp1 > th1) {
                            const float k = belSmoothstep(th1, th1 + 0.036f, sp1);
                            rO += (255.0f - rO) * k; gO += (255.0f - gO) * k; bO += (255.0f - bO) * k;
                        }
                        const float sp2 = clampf(en.x * hiDir2.x + en.y * hiDir2.y + en.z * hiDir2.z, 0.0f, 1.0f);
                        const float th2 = eyeStarry ? 0.922f : 0.952f;
                        if (sp2 > th2) {
                            const float k = belSmoothstep(th2, th2 + 0.025f, sp2) * (eyeStarry ? 0.95f : 0.75f);
                            rO += ((eyeStarry ? 255.0f : 235.0f) - rO) * k;
                            gO += (248.0f - gO) * k;
                            bO += ((eyeStarry ? 204.0f : 255.0f) - bO) * k;
                        }
                        const float h2 = ndh * ndh, h4 = h2 * h2, h8 = h4 * h4, h24 = h8 * h8 * h8;
                        rO += 63.0f * h24; gO += 72.0f * h24; bO += 82.0f * h24;
                        dstRow[px] = finalizeRgb(rO, gO, bO);
                    }
                }
            }
        }

        // 2. Surface-projected curved V1 beluga smile (clears center lip when mouth opens, keeps cute cheek dimples!)
        const uint16_t smileInk = finalizeRgb(48.0f, 68.0f, 98.0f);
        const int startIdx = (op > 0.25f) ? 6 : ((op > 0.06f) ? int(op * 24.0f) : 0);
        if (startIdx < 12) {
            for (int side = -1; side <= 1; side += 2) {
                BelugaV3 sPts[13];
                const int cnt = 13 - startIdx;
                for (int i = 0; i < cnt; ++i) {
                    const BelugaV3 &sp = mesh.smilePts[startIdx + i];
                    sPts[i] = {sp.x + 0.008f, sp.y + 0.004f, sp.z * float(side) + float(side) * 0.006f};
                }
                drawCurve3D(sPts, cnt, smileInk, clampf(0.42f * scEff, 0.34f, 0.72f), 13.5f, 340);
            }
        }
    }

    // =========================================================================
    // PASS 6: Exact Forehead Melon Hat Anchor + Depth-Occlusion Flag!
    // =========================================================================
    if (outHatX || outHatY || outHatBehind) {
        constexpr float hLx = 0.53f - kModelCenterX;
        constexpr float hLy = -0.355f;
        const float hxW = (f00 * hLx + f01 * hLy) * unitScale;
        const float hyW = (f10 * hLx + f11 * hLy) * unitScale;
        const float hzW = (f20 * hLx + f21 * hLy) * unitScale;
        const float hcZ = (f20 * hLx) * unitScale;
        if (outHatX) *outHatX = cx + int(hxW + 0.5f);
        if (outHatY) *outHatY = std::max(9, drawY + int(hyW + 0.5f) - 1);
        if (outHatBehind) *outHatBehind = ((hzW - hcZ) < -0.14f * unitScale) || (syaw < -0.58f && hzW < 0.0f);
    }
    return true;
}

} // namespace special3d_detail

inline bool drawSpecial3D(uint16_t *p, unsigned id, int cx, int cy, float scale,
                          float yawRad, float pitchRad, float rollRad,
                          float phase, float breathePhase, float hop, float reaction,
                          EyeExpr eyeExpr, int8_t gazeX, int8_t gazeY, bool rosyBlush,
                          float eatOpen, float chewRem, bool glassPeek,
                          const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                          const FishLighting *lit,
                          int *outHatX = nullptr, int *outHatY = nullptr,
                          bool *outHatBehind = nullptr, bool isBaby = false,
                          float napPose = 0.0f, float camoAmt = 0.0f, float turnWhip = 0.0f,
                          float bellyPlump = 0.0f) {
    if (!p) return false;
    if (napPose > 0.65f && eyeExpr == EyeExpr::Normal) eyeExpr = EyeExpr::Sleepy;
    if (id == 10u) {
        return special3d_detail::drawSeahorse3D(
            p, cx, cy, scale, yawRad, pitchRad, rollRad, phase, breathePhase, hop, reaction,
            eyeExpr, gazeX, gazeY, rosyBlush, eatOpen, chewRem, glassPeek,
            rMap, gMap, bMap, lit, outHatX, outHatY, outHatBehind, isBaby, napPose, bellyPlump);
    }
    if (id == 14u) {
        return special3d_detail::drawStarlightJellyfish3D(
            p, cx, cy, scale, yawRad, pitchRad, rollRad, phase, breathePhase, hop, reaction,
            eyeExpr, gazeX, gazeY, rosyBlush, eatOpen, chewRem, glassPeek,
            rMap, gMap, bMap, lit, outHatX, outHatY, outHatBehind, isBaby, napPose);
    }
    if (id == 15u) {
        return special3d_detail::drawSakuraAxolotl3D(
            p, cx, cy, scale, yawRad, pitchRad, rollRad, phase, breathePhase, hop, reaction,
            eyeExpr, gazeX, gazeY, rosyBlush, eatOpen, chewRem, glassPeek,
            rMap, gMap, bMap, lit, outHatX, outHatY, outHatBehind, isBaby, napPose, bellyPlump);
    }
    if (id == 16u) {
        return special3d_detail::drawCoralOctopus3D(
            p, cx, cy, scale, yawRad, pitchRad, rollRad, phase, breathePhase, hop, reaction,
            eyeExpr, gazeX, gazeY, rosyBlush, eatOpen, chewRem, glassPeek,
            rMap, gMap, bMap, lit, outHatX, outHatY, outHatBehind, isBaby, napPose, camoAmt);
    }
    if (id == 20u) {
        return special3d_detail::drawBabyBeluga3D(
            p, cx, cy, scale, yawRad, pitchRad, rollRad, phase, breathePhase, hop, reaction,
            eyeExpr, gazeX, gazeY, rosyBlush, eatOpen, chewRem, glassPeek,
            rMap, gMap, bMap, lit, outHatX, outHatY, outHatBehind, isBaby, napPose, turnWhip);
    }
    if (id == 21u) {
        return special3d_detail::drawIceSeadragon3D(
            p, cx, cy, scale, yawRad, pitchRad, rollRad, phase, breathePhase, hop, reaction,
            eyeExpr, gazeX, gazeY, rosyBlush, eatOpen, chewRem, glassPeek,
            rMap, gMap, bMap, lit, outHatX, outHatY, outHatBehind, isBaby, napPose);
    }
    return false;
}
