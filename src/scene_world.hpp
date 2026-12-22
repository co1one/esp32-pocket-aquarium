// Pocket Crayon Aquarium — SWAR IRAM primitives, sprites, fish, wonders, big clock & tank renderer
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

// v29.8 True 2D Checkerboard Fractional Span Blender (eliminates horizontal Venetian-blind banding in Aurora & Moonbeam!)
static AQ_IRAM void blendSpanDither2D(uint16_t *row, int x0, int x1, int y, uint32_t colPack, float fAlpha) {
    if (x0 > x1 || fAlpha < 0.22f) return;
    const unsigned baseA = static_cast<unsigned>(fAlpha);
    const float frac = fAlpha - float(baseA);
    if (frac < 0.25f) {
        if (baseA > 0u) blendSpanFast(row, x0, x1, colPack * baseA + 0x01004008u, 16u - baseA);
    } else if (frac >= 0.75f) {
        const unsigned hiA = std::min(15u, baseA + 1u);
        blendSpanFast(row, x0, x1, colPack * hiA + 0x01004008u, 16u - hiA);
    } else {
        const unsigned hiA = std::min(15u, baseA + 1u);
        const uint32_t hiMul = colPack * hiA + 0x01004008u;
        const unsigned hiInv = 16u - hiA;
        if (baseA == 0u) {
            int x = x0 + (((x0 + y) & 1) ? 1 : 0);
            for (; x <= x1; x += 2) {
                const uint32_t d = packRgb565(row[x]);
                const uint32_t r = ((hiMul + d * hiInv) >> 4) & 0x07E0F81Fu;
                row[x] = uint16_t(r | (r >> 16));
            }
        } else {
            const uint32_t loMul = colPack * baseA + 0x01004008u;
            const unsigned loInv = 16u - baseA;
            for (int x = x0; x <= x1; ++x) {
                const uint32_t d = packRgb565(row[x]);
                const uint32_t r = (((((x + y) & 1) == 0) ? (hiMul + d * hiInv) : (loMul + d * loInv)) >> 4) & 0x07E0F81Fu;
                row[x] = uint16_t(r | (r >> 16));
            }
        }
    }
}

// v29.8 Zero-sqrtf Quartic Radial Watercolor Glow with 2x2 Bayer micro-dither (zero hard ellipse seams!)
static AQ_IRAM void drawRadialWatercolorGlow(uint16_t *p, int cx, int cy, int rx, int ry,
                                             uint16_t col, float peakA) {
    if (rx <= 0 || ry <= 0 || peakA < 0.35f) return;
    static constexpr float bayer[4] = {0.125f, 0.625f, 0.875f, 0.375f};
    const float invRx2 = 1.0f / float(rx * rx);
    const float invRy2 = 1.0f / float(ry * ry);
    const int y0 = std::max(0, cy - ry), y1 = std::min(H - 1, cy + ry);
    const int x0 = std::max(0, cx - rx), x1 = std::min(W - 1, cx + rx);
    for (int py = y0; py <= y1; ++py) {
        const float dy = float(py - cy);
        const float ny2 = dy * dy * invRy2;
        if (ny2 >= 1.0f) continue;
        uint16_t *row = p + py * W;
        const int bRow = (py & 1) << 1;
        for (int px = x0; px <= x1; ++px) {
            const float dx = float(px - cx);
            const float t2 = dx * dx * invRx2 + ny2;
            if (t2 >= 1.0f) continue;
            const float inv = 1.0f - t2;
            const unsigned a = static_cast<unsigned>(peakA * inv * inv + bayer[bRow | (px & 1)]);
            if (a > 0u) blendPixel(row[px], col, std::min(15u, a));
        }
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
    int16_t *const colShift = sharedDrawScratch;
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

// v30.0 Per-Pixel 2D-SDF 3D Normal-Map Clay/Water Volumetric Lighting Parameters (precomputed ONCE per fish!)
struct SDF3DParams {
    int16_t lxI = 0;        // Fish-local key light X (-16..+16)
    int16_t lyI = -14;      // Fish-local key light Y (-16..+16, -y = overhead)
    int16_t lzI = 8;        // Fish-local key light Z (+8 toward camera)
    int16_t hxI = 0;        // Blinn-Phong halfway vector X
    int16_t hyI = -8;       // Blinn-Phong halfway vector Y
    int16_t hzI = 14;       // Blinn-Phong halfway vector Z
    uint32_t rimPack = 0;   // Warm sunlit / moonlit key diffuse highlight
    uint32_t specPack = 0;  // Crisp glossy wet dome specular highlight
    uint32_t shadePack = 0; // Rich cool marine-indigo sculptural core shadow
    uint32_t bouncePack = 0;// Warm sand / clam / cave hearth underside bounce
    uint32_t sssPack = 0;   // Translucent thin-fin backlit glow (Subsurface Scattering)
    uint32_t inkRimPack = 0;// Sunlit/moonlit warm-lifted top crayon outline
    uint32_t fogPack = 0;   // 3-tier aerial perspective water-haze color
    uint8_t keyBoost = 22;  // Diffuse key gain
    uint8_t specBoost = 6;  // Specular peak alpha16 (0..8)
    uint8_t shadeBoost = 24;// Core-shadow gain
    uint8_t bounceStr = 0;  // Bottom bounce strength (0..7)
    uint8_t sssStr = 0;     // Thin-fin backlit translucency (0..4)
    uint8_t fogA16 = 0;     // Aerial perspective haze (0..9)
    uint8_t caustStr = 0;   // Live curved 3D scale caustic shimmer (0..4)
    uint8_t caustPhaseI = 0;// Animated integer phase (0..15)
    uint8_t fresnelStr = 0; // v31.1 True 3D upper-contour Fresnel rim glow (0..6, vivid in Day & Night!)
    bool litInk = true;     // Directional top-ridge crayon outline softening
};

// v30.0/v31.1 Zero-Float Per-Pixel 2D-SDF 3D Normal-Map + Fresnel Rim Shader (reads 12 free upper bits of uint32_t sprite pixel!)
static inline void blendSrcPixelSDF3D(uint16_t &destination, uint32_t packed,
                                      const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                      const SDF3DParams &sp, int8_t colBias) {
    const unsigned alpha = (packed >> 16) & 15u;
    if (!alpha) return;
    uint16_t source = applyTint(uint16_t(packed), rMap, gMap, bMap);
    const int nx = int((packed >> 20) & 15u) - 7;
    const int ny = int((packed >> 24) & 15u) - 7;
    const int hQ = int((packed >> 28) & 15u);
    const int nz = 3 + ((hQ * 5) >> 4);
    const int ndotl = nx * int(sp.lxI) + ny * int(sp.lyI) + nz * int(sp.lzI) + int(colBias) * 12;
    const bool isDarkInk = ((source >> 11) < 9u && ((source >> 5) & 63u) < 18u && (source & 31u) < 14u);
    if (isDarkInk) {
        if (sp.litInk && ny <= -2 && ndotl > 40 && sp.fogA16 <= 5u) {
            const uint32_t s = packRgb565(source);
            const unsigned ia = (ndotl > 72) ? 7u : 4u;
            const uint32_t m = ((s * (16u - ia) + sp.inkRimPack * ia + 0x01004008u) >> 4) & 0x07E0F81Fu;
            source = uint16_t(m | (m >> 16));
        }
    } else {
        uint32_t s = packRgb565(source);
        if (hQ <= 3 && sp.sssStr > 0u && ndotl > 4) {
            const unsigned sa = std::min<unsigned>(sp.sssStr, unsigned(4 - hQ));
            if (sa > 0u) s = ((s * (16u - sa) + sp.sssPack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
        }
        // v31.1 True 3D Fresnel upper-ridge rim light (makes plump hand-drawn figurines pop off the water day & night!)
        unsigned fresA = 0u;
        if (sp.fresnelStr > 0u && hQ >= 2 && hQ <= 8 && ny <= 1) {
            const int gCurve = (9 - hQ) * (2 - ny); // Peaks along rounded dorsal back & upper cheek contour!
            fresA = std::min<unsigned>(5u, unsigned((gCurve * int(sp.fresnelStr)) >> 5));
        }
        if (ndotl > 34) {
            unsigned da = unsigned(((ndotl - 34) * int(sp.keyBoost)) >> 8) + fresA;
            if (hQ <= 4 && ny <= -2) da += 2u;
            if (sp.caustStr > 0u && ny <= 0 && hQ >= 4) {
                const unsigned cTri = unsigned((nx * 3 + ny * 2 + int(sp.caustPhaseI)) & 15);
                if (cTri <= 4u) da += (sp.caustStr + 1u) >> 1;
            }
            if (da > 10u) da = 10u;
            if (da > 0u) s = ((s * (16u - da) + sp.rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
        } else if (ndotl < 30) {
            unsigned sa = unsigned(((30 - ndotl) * int(sp.shadeBoost)) >> 8);
            if (sp.bounceStr > 0u && ny >= 5 && sa > 3u) sa -= 3u;
            if (sa > 10u) sa = 10u;
            if (sa > 0u) s = ((s * (16u - sa) + sp.shadePack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
            if (fresA >= 2u && ny <= -1) {
                const unsigned fa = fresA - 1u;
                s = ((s * (16u - fa) + sp.rimPack * fa + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
        } else if (fresA > 0u) {
            s = ((s * (16u - fresA) + sp.rimPack * fresA + 0x01004008u) >> 4) & 0x07E0F81Fu;
        }
        if (sp.bounceStr > 0u && ny >= 3) {
            const unsigned ba = std::min<unsigned>(7u, unsigned(((ny - 2) * int(sp.bounceStr) + 1) >> 2));
            if (ba > 0u) s = ((s * (16u - ba) + sp.bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
        }
        if (sp.specBoost > 0u && hQ >= 4 && ny <= 1) {
            const int ndoth = nx * int(sp.hxI) + ny * int(sp.hyI) + nz * int(sp.hzI);
            if (ndoth > 84) {
                const unsigned ga = std::min<unsigned>(sp.specBoost, unsigned(((ndoth - 84) * int(sp.specBoost) + 10) >> 5));
                if (ga > 0u) s = ((s * (16u - ga) + sp.specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
            }
        }
        source = uint16_t(s | (s >> 16));
    }
    if (sp.fogA16 > 0u) {
        const uint32_t s = packRgb565(source);
        const uint32_t m = ((s * (16u - sp.fogA16) + sp.fogPack * sp.fogA16 + 0x01004008u) >> 4) & 0x07E0F81Fu;
        source = uint16_t(m | (m >> 16));
    }
    if (alpha == 15u) { destination = source; return; }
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
                             const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                             float night = 0.0f, float lightDirX = -0.35f, bool lifted = false) {
    const int w = sp.width, h = sp.height;
    const int left = cx - w / 2, top = bottomY - h;
    constexpr int pad = 4;
    const float invW = 1.0f / float(w), invH = 1.0f / float(h);
    // Grounded soft 3D sand contact micro-shadow directly under the crab's belly (fades when picked up/shy)!
    if (!shy && !lifted && bottomY - 2 >= 26 && bottomY - 2 < H) {
        const uint16_t sandSh = applyTint(night > 0.45f ? rgb(34, 52, 82) : rgb(148, 122, 84), rMap, gMap, bMap);
        blendEllipse(p, cx, bottomY - 1, w / 3 + 2, 3, sandSh, night > 0.45f ? 5u : 6u);
        blendEllipse(p, cx, bottomY - 1, w / 4, 2, sandSh, night > 0.45f ? 7u : 8u);
    }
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

    // v32.0 Analytic 3D Rounded-Carapace & Pincer Dome Lighting (makes the little crab plump & glossy day & night!)
    const float wLx = clampf(lightDirX, -0.65f, 0.65f);
    const float wLy = -0.84f, wLz = 0.46f;
    const float invL = 1.0f / sqrtf(wLx * wLx + wLy * wLy + wLz * wLz);
    const float Lx = wLx * invL, Ly = wLy * invL, Lz = wLz * invL;
    const float Hx0 = Lx, Hy0 = Ly, Hz0 = Lz + 1.0f;
    const float invHVec = 1.0f / sqrtf(Hx0 * Hx0 + Hy0 * Hy0 + Hz0 * Hz0);
    const float Hx = Hx0 * invHVec, Hy = Hy0 * invHVec, Hz = Hz0 * invHVec;
    const uint32_t rimPack = packRgb565(night > 0.45f ? rgb(196, 232, 255) : rgb(255, 242, 214));
    const uint32_t specPack = packRgb565(night > 0.45f ? rgb(236, 250, 255) : rgb(255, 255, 248));
    const uint32_t shadePack = packRgb565(night > 0.45f ? rgb(26, 46, 86) : rgb(124, 54, 58));
    const uint32_t bouncePack = packRgb565(night > 0.45f ? rgb(104, 152, 198) : rgb(255, 234, 174));
    const uint32_t inkTopPack = packRgb565(night > 0.45f ? rgb(118, 154, 194) : rgb(172, 118, 108));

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
            const unsigned alpha = (packed >> 16) & 15u;
            if (!alpha) continue;
            uint16_t col = applyTint(uint16_t(packed), rMap, gMap, bMap);
            const bool isDarkInk = ((col >> 11) < 9u && ((col >> 5) & 63u) < 18u && (col & 31u) < 14u);
            // Analytic 3D dome coordinates on rounded coral shell (or mini-domes on waving pincers!)
            float gx = (su - 0.50f) * 2.85f;
            float gy = (sv - 0.48f) * 3.10f;
            if (!inLegBand && su < 0.26f) { gx = (su - 0.16f) * 7.0f; gy = (sv - 0.34f) * 5.2f; }
            else if (!inLegBand && su > 0.74f) { gx = (su - 0.84f) * 7.0f; gy = (sv - 0.34f) * 5.2f; }
            const float g2 = gx * gx + gy * gy;
            if (isDarkInk) {
                if (gy < -0.35f && g2 < 1.15f) {
                    const uint32_t s = packRgb565(col);
                    const uint32_t m = ((s * 12u + inkTopPack * 4u + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    col = uint16_t(m | (m >> 16));
                }
            } else {
                const float gClamp = std::min(0.94f, g2);
                const float nx = clampf(gx, -0.95f, 0.95f);
                const float ny = clampf(gy, -0.95f, 0.95f);
                const float nz = sqrtf(std::max(0.06f, 1.0f - gClamp));
                const float ndotl = nx * Lx + ny * Ly + nz * Lz;
                const float fres = (ny < 0.15f) ? ((1.0f - nz) * (1.0f - nz) * clampf(0.42f - ny * 0.65f, 0.0f, 0.85f)) : 0.0f;
                uint32_t s = packRgb565(col);
                if (ndotl > 0.10f) {
                    const unsigned da = std::min(9u, static_cast<unsigned>(clampf((ndotl - 0.10f) * 0.82f + fres * 0.70f, 0.0f, 1.0f) * 9.0f));
                    if (da > 0u) s = ((s * (16u - da) + rimPack * da + 0x01004008u) >> 4) & 0x07E0F81Fu;
                } else {
                    const unsigned sa = std::min(9u, static_cast<unsigned>(clampf((0.10f - ndotl) * 0.90f, 0.0f, 0.92f) * 9.0f));
                    if (sa > 0u) s = ((s * (16u - sa) + shadePack * sa + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
                // Warm beach sand bounce along underside of crab shell!
                if (ny > 0.36f && g2 < 1.15f) {
                    const unsigned ba = std::min(5u, static_cast<unsigned>((ny - 0.36f) * 7.5f));
                    if (ba > 0u) s = ((s * (16u - ba) + bouncePack * ba + 0x01004008u) >> 4) & 0x07E0F81Fu;
                }
                // Juicy curved glossy porcelain highlight on top-left carapace crown!
                if (ny < 0.12f && g2 < 0.78f && su >= 0.24f && su <= 0.76f) {
                    const float ndoth = nx * Hx + ny * Hy + nz * Hz;
                    if (ndoth > 0.84f) {
                        const float sp2 = ndoth * ndoth;
                        const float sp4 = sp2 * sp2;
                        const unsigned ga = std::min(9u, static_cast<unsigned>(clampf(sp4 * sp4 * 1.45f, 0.0f, 1.0f) * 9.0f));
                        if (ga > 0u) s = ((s * (16u - ga) + specPack * ga + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    }
                }
                col = uint16_t(s | (s >> 16));
            }
            if (alpha == 15u) dstRow[sx] = col;
            else blendPixel(dstRow[sx], col, alpha + (alpha >> 3));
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
                               const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                               bool isHumpback = false) {
    if (!p) return;
    const int srcW = sprite.width, srcH = sprite.height;
    // Blue Whale (237x64 -> 408x110 sleek colossal leviathan) & Humpback (199x78 -> 368x144 long-finned giant)!
    const int dstW = isHumpback ? int(float(srcW) * 1.85f) : int(float(srcW) * 1.72f);
    const int dstH = isHumpback ? int(float(srcH) * 1.85f) : int(float(srcH) * 1.72f);
    const int left = cx - dstW / 2, top = cy - dstH / 2;
    const int x0 = std::max(0, left), x1 = std::min(W - 1, left + dstW - 1);
    const int y0 = std::max(26, top - 16), y1 = std::min(208, top + dstH + 16);
    if (x0 > x1 || y0 > y1) return;

    // Precompute slow majestic tail-fluke & spine heave per visible screen column (static BSS, 0 stack!).
    int8_t *const colWaveY = reinterpret_cast<int8_t *>(sharedDrawScratch);
    const float invDstW = 1.0f / float(dstW);
    const float flukeBeat = elapsed * (isHumpback ? 1.05f : 1.15f);
    for (int sx = x0; sx <= x1; ++sx) {
        const float uScreen = float(sx - left) * invDstW;
        const float u = flipX ? (1.0f - uScreen) : uScreen; // u=0 tail fluke, u=1 rostrum!
        float wave = 0.0f;
        if (u < 0.36f) {
            const float tail = (0.36f - u) / 0.36f;
            wave = sinf(flukeBeat + tail * 3.2f) * tail * tail * 13.5f;
        } else if (u < 0.72f) {
            wave = sinf(flukeBeat + (1.0f - u) * 2.0f) * 1.8f;
        }
        colWaveY[sx] = int8_t(clampf(wave, -20.0f, 20.0f));
    }

    // Slow sweeping pectoral flipper scalars (calibrated separately for realistic Blue Whale & long-finned Humpback!)
    const float flipPhase = elapsed * (isHumpback ? 0.78f : 0.85f);
    const float flipMoveX = -cosf(flipPhase) * (isHumpback ? 4.8f : 3.2f);
    const float flipMoveY = sinf(flipPhase) * (isHumpback ? 4.2f : 2.6f);
    const float flipSvStart = isHumpback ? 0.46f : 0.54f;
    const float flipU0 = isHumpback ? 0.40f : 0.48f;
    const float flipU1 = isHumpback ? 0.72f : 0.72f;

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
            if (sv > flipSvStart && u >= flipU0 && u <= flipU1) {
                const float fW = clampf((sv - flipSvStart) / 0.38f, 0.0f, 1.0f) *
                                 clampf(std::min((u - flipU0) * 7.5f, (flipU1 - u) * 7.5f), 0.0f, 1.0f);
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
        const bool isHumpback = (wonder.variant == 1u);
        const int wx = int(wonder.x), wy = int(wonder.y);
        // Wide luminous surface shimmer glow overhead clipped strictly below live tilted waterline!
        for (int dx = -112; dx <= 112; dx += 2) {
            const int px = wx + dx;
            if (px >= 0 && px < W) {
                const int sySurf = std::max(16, int(waterSurfaceYAt(float(px)) + 2.0f));
                if (sySurf < H - 4) {
                    const unsigned a = static_cast<unsigned>(clampf((1.0f - fabsf(float(dx)) / 116.0f) * 5.5f, 0.0f, 5.5f));
                    blendPixel(p[sySurf * W + px], rgb(224, 250, 248), a);
                    blendPixel(p[(sySurf + 1) * W + px], rgb(206, 244, 246), a);
                }
            }
        }
        drawLeviathanWhale(p, isHumpback ? wonder_sprites::humpback : wonder_sprites::whale, wx, wy, flipX, night, mistCol,
                           wonder.elapsed, rMap, gMap, bMap, isHumpback);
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
    const float openAmt = surfaceOpenAmount();
    // v29.8 Gentle diagonal raindrop streaks falling cleanly from sky to the REAL tilted waterline!
    const int streakCount = wonderRain ? 16 : 10;
    const float tiltSlopeX = clampf(-tiltX * 0.35f + 0.32f, -0.45f, 0.72f);
    for (int i = 0; i < streakCount; ++i) {
        const float cyc = fmodf(rainClk * (1.7f + (i % 4) * 0.35f) + i * 0.27f, 1.0f);
        const int rx = 18 + ((i * 37 + 11) % (W - 36));
        const float surfY = clampf(waterSurfaceYAt(float(rx)), 10.0f, 108.0f);
        const float travelY = std::max(28.0f, surfY + 10.0f);
        const int ry = int(cyc * travelY);
        const int maxDropY = int(surfY + 6.0f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - cyc * 0.50f) * lvl * 13.0f, 0.0f, 13.0f));
        if (a && ry <= maxDropY) {
            for (int k = 0; k < 9; ++k) {
                const int px = rx + int(float(k) * tiltSlopeX);
                const int py = ry - k;
                if (px >= 1 && px < W - 1 && py >= 0 && py < H && py <= maxDropY) {
                    const unsigned ka = a * (10 - k) / 10;
                    blendPixel(p[py * W + px], dropCore, ka);
                    blendPixel(p[py * W + px - 1], dropTint, ka / 2);
                }
            }
        }
    }
    // v29.8 Expanding double-ring concentric raindrop ripples anchored onto the real 3D tilted water surface!
    static constexpr float rainDepth[3] = {0.22f, 0.56f, 0.86f};
    const int rippleCount = wonderRain ? 8 : 5;
    for (int i = 0; i < rippleCount; ++i) {
        const float cyc = fmodf(rainClk * (0.78f + (i % 3) * 0.20f) + i * 0.37f, 1.0f);
        const int rawCx = 36 + ((i * 41 + 17) % (W - 72));
        const float rZ = rainDepth[i % 3];
        const int cx = int(clampf(surfacePerspectiveX(float(rawCx), rZ), 22.0f, float(W - 22)) + 0.5f);
        const int cy = int(clampf(waterSurfaceYAtDepth(float(rawCx), rZ), 8.0f, 112.0f) + 0.5f);
        const float pScale = surfacePerspectiveScale(rZ);
        const int rx = std::max(2, int((3.0f + cyc * 16.0f) * pScale));
        const int ry = std::max(1, int((1.0f + cyc * 4.5f) * pScale * (1.0f + openAmt * 0.55f)));
        const unsigned a = static_cast<unsigned>(clampf((1.0f - cyc) * lvl * 14.0f, 0.0f, 14.0f));
        if (!a) continue;
        for (int step = 0; step < 24; ++step) {
            const float ang = step * (6.2831853f / 24.0f);
            const int px = cx + int(fastCos(ang) * float(rx));
            const int py = cy + int(fastSin(ang) * float(ry));
            if (px >= 0 && px < W && py >= 1 && py < H - 1) {
                blendPixel(p[(py + 1) * W + px], ringShadow, a / 2);
                blendPixel(p[py * W + px], ringCol, a);
            }
            if (cyc > 0.25f) {
                const int ix = cx + int(fastCos(ang) * (float(rx) * 0.55f));
                const int iy = cy + int(fastSin(ang) * (float(ry) * 0.55f));
                if (ix >= 0 && ix < W && iy >= 0 && iy < H) blendPixel(p[iy * W + ix], ringCol, a * 2 / 3);
            }
        }
        // Cute tiny splash bead leaping right off the live tilted wave surface as the raindrop hits!
        if (cyc < 0.25f) {
            const int sy = cy - int(fastSin(cyc * 12.56f) * 5.0f * pScale);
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
    float sandBounce = 0.0f;
    uint16_t sandBounceCol = 0;
    float lightDirX = -0.35f;   // v30.0 Real-time RTC sun / moonlight horizontal direction [-0.7..+0.7]
    uint16_t sssCol = 0;        // v30.0 Warm translucent thin-fin backlit glow tint
    uint16_t inkRimCol = 0;     // v30.0 Sunlit/moonlit top-ridge outline softening tint
};

#include "fish_3d.hpp"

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
                     const FishLighting *lit = nullptr,
                     float perspTilt = 0.0f, int8_t turnSide = 1,
                     float yaw3D = 99.0f, int *outHatX = nullptr, int *outHatY = nullptr) {
    if (!p || id >= TotalSpeciesCount) return;
    const auto &sprite = fish_sprites::sprites[id];
    const float puffAmt = isPuffer(id) ? clampf(puff, 0, 1.55f) : 0.0f;
    // v32.0 Route ALL 16 bilateral fish & cetaceans to our spotless Cute-3D Analytic Ellipsoid/Cube/Sphere
    // whenever turning through Front/Rear view (|cos(yaw)| < 0.56) OR when a Puffer is inflated (puffAmt > 0.22)!
    // During normal side & 3/4 swimming (|cos(yaw)| >= 0.56), 100% of our adorable 44x44 hand-drawn sprites shine!
    const float effFaceIn = fabsf(facing) > 0.001f ? clampf(facing, -1.0f, 1.0f) : (direction >= 0 ? 1.0f : -1.0f);
    float resolvedYaw = yaw3D;
    if (resolvedYaw > 50.0f || (fabsf(effFaceIn) > 0.50f && fastCos(resolvedYaw) * effFaceIn < -0.15f)) {
        const float baseY = acosf(effFaceIn);
        resolvedYaw = (turnSide >= 0 ? baseY : -baseY);
        if (glassPeek) resolvedYaw = (effFaceIn >= 0.0f) ? 1.18f : 1.96f;
    }
    const bool useCuteFront3D = lit != nullptr && lit->enabled && fish3d::FrontSpecs[id].enabled && camoAmt < 0.02f &&
                                ((isPuffer(id) && puffAmt > 0.22f) || fabsf(fastCos(resolvedYaw)) < 0.56f);
    if (useCuteFront3D) {
        const float giggleAmp3 = clampf(giggleRem, 0.0f, 1.0f);
        const float giggleWave3 = giggleAmp3 > 0.01f ? fastSin(phase * 15.5f) * giggleAmp3 : 0.0f;
        const float rawPitch3 = (smoothPitch < 50.0f) ? smoothPitch : clampf(vy * 0.0065f, -0.18f, 0.18f);
        const float pitch3D = clampf(-rawPitch3 * 1.25f, -0.36f, 0.36f);
        const float roll3D = rollAngle + giggleWave3 * 0.16f;
        EyeExpr resolvedEye = eyeExpr;
        if (resolvedEye == EyeExpr::Normal) {
            if (scared > 0.0f || puffAmt > 0.18f) resolvedEye = EyeExpr::Surprised;
            else if (reaction > 0.35f) resolvedEye = EyeExpr::Happy;
            else if (blink) resolvedEye = EyeExpr::Blink;
        }
        const int jx3 = (isPuffer(id) && puffAmt > 1.05f) ? int(fastSin(phase * 22.0f) * 1.8f)
                      : giggleAmp3 > 0.01f ? int(giggleWave3 * 2.0f) : 0;
        const int jy3 = (isPuffer(id) && puffAmt > 1.05f) ? int(fastCos(phase * 19.0f) * 1.5f)
                      : giggleAmp3 > 0.01f ? int(fabsf(giggleWave3) * -1.6f) : 0;
        fish3d::drawCute3DBody(p, id, x + jx3, y + jy3, size, resolvedYaw, pitch3D, roll3D,
                               phase, puffAmt, breathePhase, chompPulse, cStart, hop, stuffed, reaction,
                               resolvedEye, gazeX, gazeY, rosyBlush, eatOpen, chewRem, glassPeek,
                               rMap, gMap, bMap, lit, outHatX, outHatY);
        return;
    }
    // v33.0 True Cute-3D Analytic Baby Sea Turtle Front/3-4/Rear Turnaround Engine (tank turns + Guide turntable!)
    if (id == 17 && lit != nullptr && lit->enabled && camoAmt < 0.02f && fabsf(fastCos(resolvedYaw)) < 0.62f) {
        const float giggleAmpT = clampf(giggleRem, 0.0f, 1.0f);
        const float giggleWaveT = giggleAmpT > 0.01f ? fastSin(phase * 15.5f) * giggleAmpT : 0.0f;
        const float rawPitchT = (smoothPitch < 50.0f) ? smoothPitch : clampf(vy * 0.0085f, -0.18f, 0.18f);
        const float pitchT = clampf(-rawPitchT * 1.15f, -0.34f, 0.34f);
        const float rollT = rollAngle + giggleWaveT * 0.14f;
        EyeExpr resolvedEyeT = eyeExpr;
        if (resolvedEyeT == EyeExpr::Normal) {
            if (scared > 0.0f) resolvedEyeT = EyeExpr::Surprised;
            else if (reaction > 0.35f) resolvedEyeT = EyeExpr::Happy;
            else if (blink) resolvedEyeT = EyeExpr::Blink;
        }
        const int jxT = (quirk == FishQuirk::TurtleTuck) ? int(fastSin(phase * 14.0f) * 1.4f)
                      : giggleAmpT > 0.01f ? int(giggleWaveT * 2.0f) : 0;
        const int jyT = giggleAmpT > 0.01f ? int(fabsf(giggleWaveT) * -1.4f) : 0;
        fish3d::drawSeaTurtle3D(p, x + jxT, y + jyT, size, resolvedYaw, pitchT, rollT,
                                phase, breathePhase, hop, quirk == FishQuirk::TurtleTuck, reaction,
                                resolvedEyeT, gazeX, gazeY, rosyBlush, glassPeek,
                                rMap, gMap, bMap, lit, outHatX, outHatY);
        return;
    }
    // v31.1 Species-calibrated 3D Ellipsoid Plump Turnaround (NEVER squashes paper-flat!) + Near/Far Arc Depth Swell!
    float turnScaleX = 1.0f;
    float turnPlumpY = 1.0f;
    float turnDepthScale = 1.0f;
    float turnAmt = 0.0f;
    int turnDipY = 0;
    if (fabsf(facing) > 0.001f) {
        direction = facing >= 0.0f ? 1 : -1;
        const float af = fastSin(clampf(fabsf(facing), 0.0f, 1.0f) * 1.5707963f);
        turnAmt = (id == 14) ? 0.0f : clampf(1.0f - af, 0.0f, 1.0f);
        const float thickR = fish3d::thickRatio(id, puffAmt);
        turnScaleX = (id == 14) ? (0.94f + 0.06f * af)
                                : sqrtf(af * af + thickR * thickR * (1.0f - af * af));
        turnPlumpY = (id == 14) ? 1.0f : (1.0f + 0.10f * turnAmt);
        turnDepthScale = (id == 14) ? 1.0f : (1.0f + (turnSide >= 0 ? 0.08f : -0.06f) * turnAmt);
        turnDipY = (id == 14) ? 0 : int(turnAmt * (turnSide >= 0 ? 2.4f : -1.4f));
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
    // v31.0 Softened, volume-preserving stretch (eliminates rubbery/taffy distortion on diagonal hops & yawns!)
    const float hopStretch = hop > 0.01f ? fastSin(hop * 3.14159f) * 0.07f : 0.0f;
    const float tuckScale = (id == 17 && quirk == FishQuirk::TurtleTuck) ? 0.92f : 1.0f;
    const float flareScale = ((id == 11 || id == 2) && quirk != FishQuirk::SulkyPout &&
                              (reaction > 0 || quirk == FishQuirk::TerritorialFlare)) ? 1.13f : 1.0f;
    const float octoNapX = (id == 16) ? (1.0f + 0.07f * napPose) : 1.0f;
    const float octoNapY = (id == 16) ? (1.0f - 0.05f * napPose) : 1.0f;
    const float yawnX = 1.0f + 0.06f * clampf(stretchAmt, 0.0f, 1.0f);
    const float yawnY = 1.0f - 0.04f * clampf(stretchAmt, 0.0f, 1.0f);
    // v32.0 Guppy graceful +10% showcase bloom so its wide rainbow mosaic silk fan tail shines crisply!
    const float guppyGrace = (id == 5) ? 1.10f : 1.0f;
    const float growthY = (1.0f + .94f * puffAmt) * puffBounce * flareScale * tuckScale * turnPlumpY * turnDepthScale * chompY * cStartY * octoNapY * yawnY * guppyGrace * (1.0f + hopStretch + jellySquish + breathWave) * (stuffed ? 1.06f : 1.0f);
    const float growthX = (1.0f + .94f * puffAmt) * (2.0f - puffBounce) * flareScale * tuckScale * turnDepthScale * chompX * cStartX * octoNapX * yawnX * guppyGrace * (1.0f - hopStretch * 0.45f - jellySquish * 0.92f - breathWave * 0.45f) * turnScaleX * (stuffed ? 1.03f : 1.0f);
    const int height = std::max(1, int(sprite.displayHeight * size * growthY + .5f));
    const int width = std::max(1, int(sprite.width * sprite.displayHeight * size * growthX / sprite.height + .5f));
    const bool wingSwimmer = false;                           // Reserved
    const bool glideSwimmer = (id == 17 || id == 20 || id == 21); // Sea Turtle, Beluga & Ice Leafy Seadragon glide!
    const bool hoverSwimmer = (id == 18);                     // Yellow Boxfish rigid hover + busy tail-fan!
    const bool uprightSwimmer = (id == 10);                   // Seahorse upright bob + fluttering dorsal fin!
    const int swimBob = id == 14 ? int(fastSin(phase * 1.38f) * 2.8f)
                      : id == 17 ? int(fastSin(phase * 0.72f) * 1.6f)
                      : id == 16 ? int(fastSin(phase * 0.90f) * 2.4f)
                      : id == 21 ? int(fastSin(phase * 0.95f) * 1.9f)
                      : uprightSwimmer ? int(fastSin(phase * 1.25f) * 1.8f)
                      : hoverSwimmer ? int(fastSin(phase * 1.35f) * 1.2f) : 0;
    // Smooth velocity-coupled pitch (v31.0: use TRUE rigid 2D rotation instead of ugly parallelogram shear!)
    const float rawPitch = (smoothPitch < 50.0f) ? smoothPitch
                         : (id == 16 || wingSwimmer || uprightSwimmer) ? 0.0f
                         : id == 14 ? clampf(vy * 0.004f, -0.09f, 0.09f)
                         : hoverSwimmer ? (sinf(phase * 0.9f) * 0.05f)
                         : (clampf(vy * (glideSwimmer ? 0.0085f : 0.0065f), -0.18f, 0.18f) +
                            (glideSwimmer ? sinf(phase * 0.65f) * 0.055f : 0.0f));
    // Keep Jellyfish (id=14) & gentle-gliding Sea Turtle (id=17) inside articulated2D so tendrils & wing-flippers stay 100% fluid!
    const bool useRigidPitch = (id != 10 && id != 14 && id != 16 &&
                                fabsf(rawPitch) > (id == 17 ? 0.115f : 0.040f));
    const float giggleAmp = clampf(giggleRem, 0.0f, 1.0f);
    const float giggleWave = giggleAmp > 0.01f ? fastSin(phase * 15.5f) * giggleAmp : 0.0f;
    const float effRoll = rollAngle + giggleWave * 0.16f + (useRigidPitch ? (rawPitch * (direction >= 0 ? 1.0f : -1.0f)) : 0.0f);
    const int jitterX = (isPuffer(id) && puffAmt > 1.05f) ? int(fastSin(phase * 22.0f) * 1.8f)
                      : (id == 17 && quirk == FishQuirk::TurtleTuck) ? int(fastSin(phase * 14.0f) * 1.4f)
                      : giggleAmp > 0.01f ? int(giggleWave * 2.2f) : 0;
    const int jitterY = (isPuffer(id) && puffAmt > 1.05f) ? int(fastCos(phase * 19.0f) * 1.5f)
                      : giggleAmp > 0.01f ? int(fabsf(giggleWave) * -1.8f) : 0;
    const int drawX = x + jitterX;
    const int drawY = y - int(hopStretch * 28.0f) + swimBob + turnDipY + jitterY;
    const int left = drawX - width / 2, top = drawY - height / 2;
    const uint16_t ink = rgb(39, 47, 78);
    const float pitch = useRigidPitch ? 0.0f
                      : (id == 14) ? (direction * 0.05f + clampf(rawPitch, -0.055f, 0.055f))
                      : (clampf(rawPitch, -0.055f, 0.055f) * (direction >= 0 ? 1.0f : -1.0f));

    // Smooth multi-step feathered bioluminescent pastel halo + 3D bell-underside glow behind Starlight Jellyfish!
    const float jellyOrbit = (id == 14) ? clampf(fastSin(resolvedYaw), -1.0f, 1.0f) : 0.0f;
    if (id == 14) {
        const unsigned hBoost = (quirk == FishQuirk::JellyPulse || jellySquish > 0.04f) ? 1u : 0u;
        blendEllipse(p, drawX, drawY - 2, width * 3 / 4 + 4, height / 2 + 6, rgb(198, 184, 255), 1u + hBoost);
        blendEllipse(p, drawX, drawY - 3, width * 2 / 3 + 2, height / 2 + 2, rgb(224, 206, 255), 2u + hBoost);
        blendEllipse(p, drawX, drawY - 4, width / 2 + 2, height / 3 + 2, rgb(244, 228, 255), 2u + hBoost);
        blendEllipse(p, drawX, drawY - 5, width / 3 + 2, height / 4 + 1, rgb(255, 248, 212), 2u);
        // Translucent luminous lavender-aqua umbrella underside cavity subtly opening as the 3D bell tilts!
        const int rimY = drawY + int(height * 0.02f);
        const int cavRx = std::max(4, int(width * 0.34f));
        const int cavRy = std::max(2, int(2.2f + fabsf(jellyOrbit) * 2.6f * size));
        blendEllipse(p, drawX + int(jellyOrbit * 2.0f), rimY, cavRx, cavRy, rgb(176, 244, 255), 3u + hBoost);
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

    // Draw real 3D back-hemisphere crayon spines for lightly puffing Puffers (0.08..0.22; >0.22 uses full 3D sphere!).
    if (isPuffer(id) && puffAmt > .08f) {
        fish3d::drawPufferSpines3D(p, drawX, drawY, std::max(5.0f, width * 0.40f), std::max(5.0f, height * 0.40f),
                                   puffAmt, resolvedYaw, clampf(-rawPitch * 1.2f, -0.35f, 0.35f), effRoll, false,
                                   rMap, gMap, bMap, lit);
    }

    // 2D Regional Limb/Fin Articulation for featured creatures (Sea Turtle flippers, Dumbo ears,
    // Axolotl legs & gills, Jellyfish tentacles, Sea Angel wings, Beluga fluke & fin, silk veil fins!),
    // while streamlined fish & tiny babies stay on the ultra-fast 1D column-shift SRAM path!
    // Stack-safe compact int16_t scratch arrays (< 560 bytes total on stack for ESP32-S3 loopTask!).
    constexpr int MaxFishW = 128;
    const int clampedW = std::min(width, MaxFishW);
    // Keep near-glass close-ups (size > 1.15f), Guppy silk tail (5), Jellyfish tendrils (14), & Sea Turtle rigid flippers (17) on high-res 44px art!
    const bool useCache = (cachedPixels != nullptr && cachedW > 0 && cachedH > 0 &&
                           size <= 1.15f && puffAmt < 0.05f && flareScale <= 1.02f &&
                           !((id == 5 || id == 14 || id == 17) && size >= 0.80f));
    const bool articulated2D = (size >= 0.72f) &&
                               (id == 0 || id == 2 || id == 4 || id == 5 || id == 8 ||
                                id == 10 || id == 11 || id == 14 || id == 15 ||
                                id == 16 || id == 17 || id == 19 || id == 20 || id == 21);

    int16_t *const colTmpA = sharedDrawScratch;
    int16_t *const colTmpB = sharedDrawScratch + (MaxFishW + 12);
    int8_t colShade[MaxFishW + 12]{};
    int16_t colStepYQ8[MaxFishW + 12]{};
    const float effPersp = (id == 14 || id == 16 || id == 10 || puffAmt > 0.25f) ? 0.0f : clampf(perspTilt, -0.30f, 0.30f);
    const bool hasKeystone = (fabsf(effPersp) > 0.025f);
    const int yPadKey = hasKeystone ? std::max(2, int(float(height) * 0.14f)) : 0;
    const float effortAmp = 0.80f + 0.75f * clampf(swimEffort, 0.0f, 1.0f);
    const float whipKick = clampf(turnWhip, -1.0f, 1.0f);
    const bool hasPairedPecFin = (id == 0 || id == 1 || id == 2 || id == 3 || id == 4 || id == 5 ||
                                  id == 6 || id == 7 || id == 8 || id == 9 || id == 12 || id == 13 ||
                                  id == 18 || id == 19 || id == 20);
    const bool zTailSwimmer = (id != 14 && id != 16 && id != 10 && id != 18);
    const float zTailSwing = zTailSwimmer ? fastSin(phase * 1.15f) : 0.0f;
    const float zTailSquash = zTailSwing * zTailSwing * 0.14f * effortAmp;

    // v29.9 Far-Side Curved Fan Pectoral Fin drawn BEHIND torso (peeks wider on 3/4 turns -> instant 3D body thickness!)
    if (size >= 0.70f && fabsf(turnScaleX) > 0.44f && puffAmt < 0.25f && fabsf(effRoll) < 0.08f && hasPairedPecFin) {
        const bool hovering = (swimEffort < 0.38f || napPose > 0.25f || reaction > 0.2f);
        const float pFreq = (id == 18) ? 6.8f : (hovering ? 5.0f : 2.6f);
        const float flapFar = fastSin(phase * pFreq + 2.25f);
        const int turnPeek = int(turnAmt * 3.8f * size);
        const int fxFar = left + int((direction >= 0 ? 0.63f : 0.37f) * width) + direction * (2 + turnPeek) - direction * int(flapFar * 1.5f);
        const int fyFar = top + int(0.67f * height) + 2 + int(fastCos(phase * pFreq + 2.25f) * 1.2f);
        if (fxFar >= 3 && fxFar < W - 3 && fyFar >= 28 && fyFar < H - 3) {
            const int rxF = (id == 7 || id == 5) ? 2 : (size >= 0.92f ? 4 : 3);
            const int ryF = hovering ? 2 : 1;
            const uint16_t farInk = applyTint(ink, rMap, gMap, bMap);
            uint16_t farCol = applyTint(species[id].fins, rMap, gMap, bMap);
            if (lit && lit->enabled) blendPixel(farCol, lit->shadeCol, 7u);
            blendEllipse(p, fxFar, fyFar, rxF, ryF + 1, farInk, 7u);
            blendEllipse(p, fxFar, fyFar, std::max(1, rxF - 1), ryF, farCol, 10u);
        }
    }

    // v30.0 Per-Pixel 2D-SDF 3D Normal-Map Clay/Water Volumetric Lighting + 3-Tier Aerial Perspective!
    const bool litOn = (lit != nullptr && lit->enabled);
    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.68f - lit->depthZ) * 14.5f, 0.0f, 9.0f)) : 0u;
    const float absFace = fabsf(facing);
    const float turnGlint = (litOn && absFace > 0.20f && absFace < 0.86f && lit->nightAmt < 0.75f)
        ? fastSin((absFace - 0.20f) / 0.66f * 3.1415926f) : 0.0f;
    // Keep Starlight Jellyfish (id=14) out of rigid rotation (except true camo fade) so its multi-strand tendrils always flow!
    const bool useRotatedOrCamo = (camoAmt > 0.02f || (id != 14 && fabsf(effRoll) > 0.025f));
    const float cosRoll = useRotatedOrCamo ? fastCos(effRoll) : 1.0f;
    const float sinRoll = useRotatedOrCamo ? fastSin(effRoll) : 0.0f;

    SDF3DParams sdf{};
    if (litOn) {
        // Dynamic 3D key light shifts smoothly across the curved cheek as fish turns through yaw3D!
        const float turnLightShift = clampf(fastSin(resolvedYaw) * 0.24f * float(direction), -0.26f, 0.26f);
        const float wLx = clampf(lit->lightDirX + turnLightShift, -0.78f, 0.78f);
        const float wLy = -0.86f;
        const float wLz = 0.42f;
        const float invL = 1.0f / sqrtf(wLx * wLx + wLy * wLy + wLz * wLz);
        const float nLx = wLx * invL, nLy = wLy * invL, nLz = wLz * invL;
        const float rotLx = useRotatedOrCamo ? ((nLx * cosRoll + nLy * sinRoll) * float(direction)) : (nLx * float(direction));
        const float rotLy = useRotatedOrCamo ? (-nLx * sinRoll + nLy * cosRoll) : nLy;
        sdf.lxI = int16_t(clampf(rotLx * 16.0f, -16.0f, 16.0f));
        sdf.lyI = int16_t(clampf(rotLy * 16.0f, -16.0f, 16.0f));
        sdf.lzI = int16_t(clampf(nLz * 16.0f, 4.0f, 16.0f));
        const float hFx = rotLx, hFy = rotLy, hFz = nLz + 0.96f;
        const float invHVec = 1.0f / sqrtf(hFx * hFx + hFy * hFy + hFz * hFz);
        sdf.hxI = int16_t(clampf(hFx * invHVec * 16.0f, -16.0f, 16.0f));
        sdf.hyI = int16_t(clampf(hFy * invHVec * 16.0f, -16.0f, 16.0f));
        sdf.hzI = int16_t(clampf(hFz * invHVec * 16.0f, 4.0f, 16.0f));

        const float nearGain = (0.80f + 0.52f * lit->depthZ) * (1.0f - float(fogA16) * 0.050f);
        const bool useClam = (lit->clamGlow >= lit->sandBounce * 0.85f && lit->clamGlow > 0.05f);
        // Keep nighttime 3D moonlight rim & dome specular luminous and crisp (never flat at 32% night brightness!)
        const uint16_t rimColUse = lit->nightAmt > 0.45f ? rgb(184, 236, 255) : lit->rimCol;
        const uint16_t specCol = lit->nightAmt > 0.45f ? rgb(234, 250, 255) : rgb(255, 255, 248);
        const uint16_t sssColUse = lit->sssCol ? lit->sssCol : (lit->nightAmt > 0.45f ? rgb(176, 224, 255) : rgb(255, 242, 198));
        const uint16_t inkRimUse = lit->inkRimCol ? lit->inkRimCol : (lit->nightAmt > 0.45f ? rgb(108, 156, 202) : rgb(148, 182, 192));
        sdf.rimPack = packRgb565(rimColUse);
        sdf.specPack = packRgb565(specCol);
        sdf.shadePack = packRgb565(lit->shadeCol);
        sdf.bouncePack = packRgb565(useClam ? lit->clamCol : lit->sandBounceCol);
        sdf.sssPack = packRgb565(sssColUse);
        sdf.inkRimPack = packRgb565(inkRimUse);
        sdf.fogPack = packRgb565(lit->fogCol);
        sdf.keyBoost = static_cast<uint8_t>(clampf(((id == 17 ? 33.0f : 29.0f) + lit->rayLit * 14.0f + turnGlint * 10.0f) * nearGain, 16.0f, 48.0f));
        sdf.shadeBoost = static_cast<uint8_t>(clampf(((id == 14) ? 20.0f : 36.0f) * nearGain, 14.0f, 48.0f));
        sdf.specBoost = (id == 21)
            ? static_cast<uint8_t>(4u)
            : (id == 14)
                ? static_cast<uint8_t>(clampf((6.8f + lit->rayLit * 2.0f) * nearGain, 4.0f, 9.0f))
                : static_cast<uint8_t>(clampf(((id == 17 ? 8.6f : 7.4f) + lit->rayLit * 2.4f + turnGlint * 1.8f) * nearGain, 3.0f, 10.0f));
        const float bVal = useClam ? (lit->clamGlow * 8.2f) : (lit->sandBounce * 7.6f);
        sdf.bounceStr = static_cast<uint8_t>(clampf(bVal, 0.0f, 7.0f));
        sdf.sssStr = (id == 14)
            ? static_cast<uint8_t>(4u)
            : static_cast<uint8_t>(clampf((3.2f + lit->rayLit * 2.0f) * (1.0f - lit->nightAmt * 0.55f) * (1.0f - float(fogA16) * 0.07f), 0.0f, 4.0f));
        sdf.fogA16 = static_cast<uint8_t>(fogA16);
        sdf.caustStr = static_cast<uint8_t>(clampf((lit->rayLit * 4.0f + (lit->depthZ > 0.65f ? 1.8f : 0.0f)) * (1.0f - lit->nightAmt * 0.72f), 0.0f, 4.0f));
        sdf.caustPhaseI = static_cast<uint8_t>(int(lit->causticPhase * 2.6f) & 15);
        sdf.fresnelStr = (id == 14)
            ? static_cast<uint8_t>(clampf((5.0f + lit->depthZ * 1.2f) * (1.0f - float(fogA16) * 0.05f), 3.0f, 6.0f))
            : static_cast<uint8_t>(clampf(((id == 17 ? 5.2f : 4.4f) + lit->depthZ * 1.6f) * (1.0f - float(fogA16) * 0.06f), 2.0f, 6.0f));
        sdf.litInk = (lit->depthZ >= 0.28f);
    }

    if (useRotatedOrCamo) {
        // Ultra-fast Q16 fixed-point rigid 2D rotated sprite path (v31.1: 32-bin tail-wave LUT + Fresnel 3D relief + ZERO shear!)
        const uint32_t *srcPix = useCache ? cachedPixels : sprite.pixels;
        const int srcW = useCache ? cachedW : int(sprite.width);
        const int srcH = useCache ? cachedH : int(sprite.height);
        const float halfW = float(width) * 0.5f;
        const float halfH = float(height) * 0.5f;
        const float absC = fabsf(cosRoll), absS = fabsf(sinRoll);
        const int boundX = std::min(88, int(halfW * absC + halfH * absS + 3.0f));
        const int boundY = std::min(88, int(halfW * absS + halfH * absC + 3.0f));
        const float invWidthF = 1.0f / std::max(1.0f, float(width));
        const float invHeightF = float(srcH) / std::max(1.0f, float(height));
        const float camoClamped = clampf(camoAmt, 0.0f, 1.0f);
        const unsigned op16 = static_cast<unsigned>(clampf(16.0f - camoClamped * 7.5f, 7.0f, 16.0f));
        const unsigned camoA16 = static_cast<unsigned>(camoClamped * 6.5f);
        const uint16_t camoTint = rgb(252, 206, 224); // Shy sakura-water shimmer!
        const bool rotTailWave = (id != 14 && id != 16 && id != 10 && puffAmt < 0.20f);
        const float rotWaveAmp = (reaction > 0 ? 1.65f : 1.15f) * effortAmp * (float(srcH) / 24.0f);
        const bool fastLit = (litOn && camoA16 == 0u && op16 >= 16u);

        // Precompute 32-bin tail-wave & cylindrical turn LUT ONCE per fish (ZERO per-pixel fastSin() calls!)
        int16_t rotWaveSy[32]{};
        int8_t rotWaveSh[32]{};
        int16_t rotSxMap[32]{};
        for (int b = 0; b < 32; ++b) {
            const float su0 = (float(b) + 0.5f) * (1.0f / 32.0f);
            float suC = su0;
            if (turnAmt > 0.04f) {
                // Strictly monotonic [0..1] -> [0..1] cylindrical wrap (ZERO tail guillotine clipping!)
                suC = clampf(su0 - turnAmt * 0.34f * su0 * (1.0f - su0) * (su0 - 0.5f), 0.0f, 0.999f);
            }
            rotSxMap[b] = int16_t(std::min(srcW - 1, int(suC * float(srcW))));
            if (rotTailWave && su0 < (id == 5 ? 0.56f : 0.46f)) {
                const float spanU = (id == 5) ? 0.56f : 0.46f;
                const float tW = (spanU - su0) / spanU;
                const float wVal = (id == 5)
                    ? (fastSin(phase * 1.85f + tW * 5.2f) * 1.35f + fastSin(phase * 3.50f - tW * 3.1f) * 0.48f) * tW
                    : (fastSin(phase * (hoverSwimmer ? 2.4f : 1.15f) + tW * 4.2f) * tW);
                rotWaveSy[b] = int16_t(roundf(wVal * rotWaveAmp + whipKick * tW * tW * 2.2f));
                rotWaveSh[b] = static_cast<int8_t>(clampf(wVal * 2.6f, -3.0f, 3.0f));
            }
        }
        // Precompute Q16 linear increments across screen X and Y (ZERO floats inside inner dx pixel loop!)
        const float suSign = (direction >= 0) ? 1.0f : -1.0f;
        const float suCenter = 0.5f;
        const int32_t dSuDxQ16 = int32_t(suSign * cosRoll * invWidthF * 65536.0f);
        const int32_t dSyDxQ16 = int32_t(-sinRoll * invHeightF * 65536.0f);
        const int32_t dSuDyQ16 = int32_t(suSign * sinRoll * invWidthF * 65536.0f);
        const int32_t dSyDyQ16 = int32_t(cosRoll * invHeightF * 65536.0f);

        const int dxStart = std::max(-boundX, -drawX);
        const int dxEnd = std::min(boundX, W - 1 - drawX);
        if (dxStart <= dxEnd) {
            const float fDy0 = float(-boundY);
            int32_t suRowQ16 = int32_t((suCenter + suSign * (float(dxStart) * cosRoll + fDy0 * sinRoll) * invWidthF) * 65536.0f);
            int32_t syRowQ16 = int32_t((halfH + (-float(dxStart) * sinRoll + fDy0 * cosRoll)) * invHeightF * 65536.0f);
            for (int dy = -boundY; dy <= boundY; ++dy, suRowQ16 += dSuDyQ16, syRowQ16 += dSyDyQ16) {
                const int screenY = drawY + dy;
                if (screenY < 26 || screenY >= H) continue;
                uint16_t *dstRow = p + screenY * W + drawX;
                int32_t suQ = suRowQ16;
                int32_t syQ = syRowQ16;
                if (fastLit) {
                    for (int dx = dxStart; dx <= dxEnd; ++dx, suQ += dSuDxQ16, syQ += dSyDxQ16) {
                        if (unsigned(suQ) >= 65536u) continue;
                        const int bin = suQ >> 11; // 0..31
                        const int sy = (syQ >> 16) - rotWaveSy[bin];
                        if (unsigned(sy) >= unsigned(srcH)) continue;
                        const int sx = (turnAmt > 0.04f) ? int(rotSxMap[bin]) : ((suQ * srcW) >> 16);
                        const uint32_t packed = srcPix[sy * srcW + sx];
                        if (packed >= 0x10000u) blendSrcPixelSDF3D(dstRow[dx], packed, rMap, gMap, bMap, sdf, rotWaveSh[bin]);
                    }
                } else {
                    for (int dx = dxStart; dx <= dxEnd; ++dx, suQ += dSuDxQ16, syQ += dSyDxQ16) {
                        if (unsigned(suQ) >= 65536u) continue;
                        const int bin = suQ >> 11;
                        const int sy = (syQ >> 16) - rotWaveSy[bin];
                        if (unsigned(sy) >= unsigned(srcH)) continue;
                        const int sx = (turnAmt > 0.04f) ? int(rotSxMap[bin]) : ((suQ * srcW) >> 16);
                        const uint32_t packed = srcPix[sy * srcW + sx];
                        if (packed >= 0x10000u) blendSrcPixelMod(dstRow[dx], packed, rMap, gMap, bMap, op16, camoTint, camoA16);
                    }
                }
            }
        }
    } else if (articulated2D) {
        const uint32_t *srcPix = useCache ? cachedPixels : sprite.pixels;
        const int srcW = useCache ? cachedW : int(sprite.width);
        const int srcH = useCache ? cachedH : int(sprite.height);
        const int pad = (id == 5 || id == 14 || id == 17) ? 5 : ((id == 16 || id == 21 || id == 15 || id == 20) ? 4 : 2);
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
        // v33.1 Baby Sea Turtle TRUE 2D Rigid Joint-Pivot Flipper Rotation (ZERO rubber stretching, ZERO chopped tip!):
        // Smooth C-infinity sea-turtle gliding cycle around exact shoulder/hip anatomical joints in 76x44 art!
        const bool turtleTuck = (id == 17 && quirk == FishQuirk::TurtleTuck);
        const float tNap = (id == 17 && !turtleTuck) ? napPose * 0.72f : 0.0f;
        const float tGlideA = fastSin(phase * 0.85f);
        const float tGlideB = fastSin(phase * 1.70f - 0.60f);
        const float tAngNear = turtleTuck ? 0.34f : ((tGlideA * 0.22f + tGlideB * 0.05f) * (1.0f - tNap) + 0.14f * tNap);
        const float tAngFar  = turtleTuck ? 0.24f : ((fastSin(phase * 0.85f + 0.28f) * 0.17f + fastSin(phase * 1.70f - 0.32f) * 0.04f) * (1.0f - tNap) + 0.10f * tNap);
        const float tAngRear = turtleTuck ? -0.26f : (fastSin(phase * 0.85f + 2.15f) * 0.12f * (1.0f - tNap) - 0.10f * tNap);
        const float tCNear = fastCos(tAngNear), tSNear = fastSin(tAngNear);
        const float tCFar  = fastCos(tAngFar),  tSFar  = fastSin(tAngFar);
        const float tCRear = fastCos(tAngRear), tSRear = fastSin(tAngRear);
        const float tPivNearX = 0.590f * fSrcW, tPivNearY = 0.535f * fSrcH;
        const float tPivFarX  = 0.785f * fSrcW, tPivFarY  = 0.495f * fSrcH;
        const float tPivRearX = 0.215f * fSrcW, tPivRearY = 0.535f * fSrcH;
        const float tInvSrcW  = 1.0f / fSrcW,   tInvSrcH  = 1.0f / fSrcH;
        const float tHeadX = turtleTuck ? -3.0f * sc : ((tGlideA * 0.45f * (1.0f - tNap) - 1.4f * tNap) * sc);
        const float tHeadY = turtleTuck ? 0.9f * sc  : ((-tGlideA * 0.35f * (1.0f - tNap) + 0.6f * tNap) * sc);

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
            } else if (id == 5) {
                // v32.0 Fancy Guppy Ethereal Dual-Harmonic Traveling Silk-Ribbon Tail Wave!
                if (suInit < 0.58f) {
                    const float t = (0.58f - suInit) / 0.58f;
                    const float silk1 = fastSin(phase * 1.85f + t * 5.2f) * 2.20f;
                    const float silk2 = fastSin(phase * 3.45f - t * 3.1f) * 0.85f;
                    w = (silk1 + silk2) * t * effortAmp * sc + whipKick * t * t * 3.1f * sc;
                }
            } else if (isVeilFish || id == 4 || id == 11) {
                const float start = (id == 19) ? 0.42f : (id == 2 ? 0.58f : 0.48f);
                if (suInit < start) {
                    const float t = (start - suInit) / start;
                    w = fastSin(phase + t * 4.4f) * t * waveAmp + whipKick * t * t * 2.8f * sc;
                }
            }
            const float turnArcY = (turnAmt > 0.04f && suInit >= 0.0f && suInit <= 1.0f)
                ? (-turnAmt * (0.5f - suInit) * (0.5f - suInit) * 3.6f * sc) : 0.0f;
            const float cw = w + turnArcY + (u - 0.5f) * pitchScale;
            colTmpA[ci] = int16_t(cw * 16.0f);
            float colShiftX = (isVeilFish && suInit < (id == 5 ? 0.54f : 0.46f))
                ? (veilTailCoeff * ((id == 5 ? 0.54f : 0.46f) - suInit)) : 0.0f;
            if (zTailSwimmer && suInit >= 0.0f && suInit < 0.38f) {
                const float tZ = (0.38f - suInit) / 0.38f;
                colShiftX -= zTailSquash * tZ * float(srcW) * 0.24f;
            }
            if (turnAmt > 0.04f && suInit >= 0.0f && suInit <= 1.0f) {
                // Strictly monotonic [0..1] -> [0..1] cylindrical surface wrap (ZERO tail guillotine cut-off!)
                colShiftX += turnAmt * 0.34f * suInit * (1.0f - suInit) * (suInit - 0.5f) * float(srcW);
            }
            colTmpB[ci] = int16_t(colShiftX * 16.0f);
            int8_t sh = 0;
            if (litOn && zTailSwimmer && suInit >= 0.0f && suInit < 0.42f) {
                const float tS = (0.42f - suInit) / 0.42f;
                sh = static_cast<int8_t>(clampf(fastSin(phase * 1.15f + tS * 2.6f) * tS * 2.8f, -3.0f, 3.0f));
            }
            colShade[ci] = sh;
            if (hasKeystone) {
                const float suCl = clampf(suInit, 0.0f, 1.0f);
                const float colGrow = clampf(1.0f + effPersp * (suCl - 0.5f) * 1.15f, 0.76f, 1.26f);
                colStepYQ8[ci] = int16_t((fSrcH * invH / colGrow) * 256.0f + 0.5f);
            }
        }
        const int32_t sxStepQ16 = int32_t(sxStep * 65536.0f);
        const int32_t startSxQ16 = int32_t(startSx * 65536.0f);
        const int halfHArt = height >> 1;
        const int halfSrcHArt = srcH >> 1;
        const int yStartArt = -pad - yPadKey;
        const int yEndArt = height + pad + yPadKey;

        for (int dy = yStartArt; dy < yEndArt; ++dy) {
            const int screenY = top + dy;
            if (screenY < 26 || screenY >= H) continue;
            const float sv = (dy + 0.5f) * invH;
            const float baseSy = sv * fSrcH;
            const int baseSyInt = int(baseSy);
            const int relYArt = dy - halfHArt;
            const float jellyRowT = (id == 14 && sv > 0.48f) ? clampf((sv - 0.48f) / 0.50f, 0.0f, 1.0f) : 0.0f;
            const float jellyBellTilt = (id == 14 && sv <= 0.50f) ? (jellyOrbit * (0.50f - sv) * 2.4f * sc) : 0.0f;
            // Expanded fixed-point integer fast path (exclude Fancy Guppy id==5 so EVERY scanline of its rainbow veil tail billows!)
            const bool rigidRow = (isVeilFish && id != 5 && sv >= 0.32f && sv <= 0.68f) ||
                                  (id == 4 && sv >= 0.28f && sv <= 0.72f) ||
                                  (id == 10 && sv <= 0.70f) ||
                                  (id == 11 && sv >= 0.36f && sv <= 0.70f) ||
                                  (id == 15 && sv >= 0.64f && sv <= 0.72f) ||
                                  (id == 16 && sv <= 0.48f) ||
                                  (id == 20 && sv <= 0.62f) ||
                                  (id == 21 && sv >= 0.38f && sv <= 0.62f);
            uint16_t *dstRow = p + screenY * W;
            if (rigidRow) {
                const int xBase = left - pad;
                const int ci0 = std::max(isVeilFish ? 0 : pad, -xBase);
                const int ci1 = std::min(isVeilFish ? totalCols : (totalCols - pad), W - xBase);
                if (ci0 < ci1) {
                    int32_t bSxQ16 = startSxQ16 + sxStepQ16 * ci0;
                    if (litOn) {
                        for (int ci = ci0; ci < ci1; ++ci, bSxQ16 += sxStepQ16) {
                            const int sx = (bSxQ16 - int32_t(colTmpB[ci]) * 4096) >> 16;
                            const int rowY = hasKeystone ? (halfSrcHArt + ((relYArt * int(colStepYQ8[ci])) >> 8)) : baseSyInt;
                            const int sy = rowY - ((colTmpA[ci] + 8) >> 4);
                            if (unsigned(sx) >= unsigned(srcW) || unsigned(sy) >= unsigned(srcH)) continue;
                            const uint32_t packed = srcPix[sy * srcW + sx];
                            if (packed >= 0x10000u) blendSrcPixelSDF3D(dstRow[xBase + ci], packed, rMap, gMap, bMap, sdf, colShade[ci]);
                        }
                    } else if (!rMap) {
                        for (int ci = ci0; ci < ci1; ++ci, bSxQ16 += sxStepQ16) {
                            const int sx = (bSxQ16 - int32_t(colTmpB[ci]) * 4096) >> 16;
                            const int rowY = hasKeystone ? (halfSrcHArt + ((relYArt * int(colStepYQ8[ci])) >> 8)) : baseSyInt;
                            const int sy = rowY - ((colTmpA[ci] + 8) >> 4);
                            if (unsigned(sx) >= unsigned(srcW) || unsigned(sy) >= unsigned(srcH)) continue;
                            const uint32_t packed = srcPix[sy * srcW + sx];
                            if (packed < 0x10000u) continue;
                            if ((packed & 0xF0000u) == 0xF0000u) { dstRow[xBase + ci] = uint16_t(packed); continue; }
                            const unsigned alpha = (packed >> 16) & 15u;
                            const unsigned a16 = alpha + (alpha >> 3);
                            const uint32_t s = packRgb565(uint16_t(packed));
                            const uint32_t d = packRgb565(dstRow[xBase + ci]);
                            const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                            dstRow[xBase + ci] = uint16_t(res | (res >> 16));
                        }
                    } else {
                        for (int ci = ci0; ci < ci1; ++ci, bSxQ16 += sxStepQ16) {
                            const int sx = (bSxQ16 - int32_t(colTmpB[ci]) * 4096) >> 16;
                            const int rowY = hasKeystone ? (halfSrcHArt + ((relYArt * int(colStepYQ8[ci])) >> 8)) : baseSyInt;
                            const int sy = rowY - ((colTmpA[ci] + 8) >> 4);
                            if (unsigned(sx) >= unsigned(srcW) || unsigned(sy) >= unsigned(srcH)) continue;
                            const uint32_t packed = srcPix[sy * srcW + sx];
                            if (packed >= 0x10000u) blendSrcPixel(dstRow[xBase + ci], packed, rMap, gMap, bMap);
                        }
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
            const float gupRowPhase = (id == 5) ? fastSin(phase * 2.45f + (sv - 0.50f) * 4.6f) * sc : 0.0f;
            const float gupFanBloom = (id == 5) ? (sv - 0.50f) * (0.14f + 0.10f * fastCos(phase * 2.15f)) * fSrcH : 0.0f;
            float su = startSu;
            float bSx = startSx;
            for (int ci = 0; ci < totalCols; ++ci, su += suStep, bSx += sxStep) {
                const int screenX = left + ci - pad;
                if (unsigned(screenX) >= unsigned(W)) continue;
                float visX = float(colTmpB[ci]) * 0.0625f;
                float visY = float(colTmpA[ci]) * 0.0625f;

                if (id == 5) {
                    // v32.0 Fancy Guppy opposing upper/lower chiffon lobe billow + graceful vertical fan bloom!
                    if (su < 0.54f) {
                        const float tG = (0.54f - su) / 0.54f;
                        const float tG2 = tG * tG;
                        visX += (gupRowPhase * 1.65f - dragPull * 0.95f) * tG;
                        visY += (gupRowPhase * 1.15f + gupFanBloom * 0.42f) * tG2;
                    } else if (vTopSv > 0.0f && su < 0.72f) {
                        const float uW = clampf((0.72f - su) * 4.5f, 0.0f, 1.0f);
                        visX += (veilCos * 1.35f - dragPull * 0.85f) * vTopSv * uW;
                        visY += veilSin * 1.25f * vTopSv * uW;
                    }
                } else if (isVeilFish) {
                    if (vTopSv > 0.0f && su < 0.74f) {
                        const float uW = clampf((0.74f - su) * 4.0f, 0.0f, 1.0f);
                        visX += veilTopX * uW; visY += veilTopY * uW;
                    } else if (vBotSv > 0.0f && su < 0.80f) {
                        const float uW = clampf((0.80f - su) * 4.545f, 0.0f, 1.0f);
                        visX += veilBotX * uW; visY += veilBotY * uW;
                    }
                } else if (id == 17) {
                    // v33.1 True 3-Layer Anatomical Rigid Joint-Pivot Articulation for Baby Sea Turtle (76x44):
                    // Layer 1 (Top): Near Front Flipper pivoting rigidly around shoulder (0.59, 0.535)
                    // Layer 2 (Mid): Solid domed carapace + gentle nodding head (never splits shoulder seam!)
                    // Layer 3 (Back): Far Front Flipper (0.785, 0.495) & Rear Hind Paddle (0.215, 0.535)
                    const float qx = bSx - visX;
                    const float qy = (hasKeystone ? (float(halfSrcHArt) + float(relYArt) * float(colStepYQ8[ci]) * (1.0f / 256.0f)) : baseSy) - visY;
                    uint32_t packedT = 0u;
                    // 1. Near front flipper (drawn on top of shell belly!)
                    {
                        const float dx = qx - tPivNearX, dy = qy - tPivNearY;
                        const float rx = tPivNearX + dx * tCNear + dy * tSNear;
                        const float ry = tPivNearY - dx * tSNear + dy * tCNear;
                        if (rx >= 0.0f && rx < fSrcW && ry >= 0.0f && ry < fSrcH) {
                            const float ru = rx * tInvSrcW, rv = ry * tInvSrcH;
                            const float axisU = 0.605f - (rv - 0.54f) * 0.54f;
                            if (rv >= 0.54f && ru <= 0.705f && fabsf(ru - axisU) <= 0.145f) {
                                const uint32_t cand = srcPix[int(ry) * srcW + int(rx)];
                                if (cand >= 0x10000u) packedT = cand;
                            }
                        }
                    }
                    // 2. Rigid domed shell + gently nodding head (masking out limbs only below their joint overlap!)
                    if (packedT == 0u) {
                        float hx = qx, hy = qy;
                        if (sv <= 0.50f && su > 0.68f) {
                            const float hw = clampf((su - 0.68f) / 0.14f, 0.0f, 1.0f) *
                                             clampf((0.50f - sv) / 0.14f, 0.0f, 1.0f);
                            hx -= tHeadX * hw; hy -= tHeadY * hw;
                        }
                        if (hx >= 0.0f && hx < fSrcW && hy >= 0.0f && hy < fSrcH) {
                            const float bu = hx * tInvSrcW, bv = hy * tInvSrcH;
                            const float axisU = 0.605f - (bv - 0.54f) * 0.54f;
                            const bool inNearBody = (bv >= 0.585f && bu <= 0.705f && fabsf(bu - axisU) <= 0.148f);
                            const bool inFarBody  = (bv >= 0.535f && bu >= 0.715f && bu <= 0.905f);
                            const bool inRearBody = (bv >= 0.525f && bu <= 0.228f);
                            if (!inNearBody && !inFarBody && !inRearBody) {
                                const uint32_t cand = srcPix[int(hy) * srcW + int(hx)];
                                if (cand >= 0x10000u) packedT = cand;
                            }
                        }
                    }
                    // 3. Far front flipper & rear hind paddle (tucked naturally behind shell!)
                    if (packedT == 0u) {
                        const float dxF = qx - tPivFarX, dyF = qy - tPivFarY;
                        const float rxF = tPivFarX + dxF * tCFar + dyF * tSFar;
                        const float ryF = tPivFarY - dxF * tSFar + dyF * tCFar;
                        if (rxF >= 0.0f && rxF < fSrcW && ryF >= 0.0f && ryF < fSrcH) {
                            const float ru = rxF * tInvSrcW, rv = ryF * tInvSrcH;
                            if (rv >= 0.495f && ru >= 0.715f && ru <= 0.905f) {
                                const uint32_t cand = srcPix[int(ryF) * srcW + int(rxF)];
                                if (cand >= 0x10000u) packedT = cand;
                            }
                        }
                    }
                    if (packedT == 0u) {
                        const float dxR = qx - tPivRearX, dyR = qy - tPivRearY;
                        const float rxR = tPivRearX + dxR * tCRear + dyR * tSRear;
                        const float ryR = tPivRearY - dxR * tSRear + dyR * tCRear;
                        if (rxR >= 0.0f && rxR < fSrcW && ryR >= 0.0f && ryR < fSrcH) {
                            const float ru = rxR * tInvSrcW, rv = ryR * tInvSrcH;
                            if (rv >= 0.50f && ru <= 0.255f) {
                                const uint32_t cand = srcPix[int(ryR) * srcW + int(rxR)];
                                if (cand >= 0x10000u) packedT = cand;
                            }
                        }
                    }
                    if (packedT >= 0x10000u) {
                        if (litOn) blendSrcPixelSDF3D(dstRow[screenX], packedT, rMap, gMap, bMap, sdf, colShade[ci]);
                        else blendSrcPixel(dstRow[screenX], packedT, rMap, gMap, bMap);
                    }
                    continue;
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
                    if (sv <= 0.50f) {
                        // 3D translucent jelly bell contraction/expansion + graceful 3D dome tilt parallax!
                        visX += (su - 0.50f) * jellyFlare * clampf(sv / 0.50f, 0.0f, 1.0f) + jellyBellTilt;
                        visY += jellyOrbit * (su - 0.50f) * 2.6f * sc;
                    } else {
                        // v33.0 Independent Multi-Strand Flowing Gossamer Tentacles (smooth continuous silk-ribbon harmonics!)
                        const float strandPh = su * 8.2f;
                        const float w1 = fastSin(phase * 1.75f - jellyRowT * 4.4f + strandPh) * 2.05f;
                        const float w2 = fastSin(phase * 2.95f - jellyRowT * 2.3f - strandPh * 0.65f) * 0.72f;
                        visX += (w1 + w2 + jellyOrbit * 2.5f - (1.20f + finDrag * 1.70f) * direction) * jellyRowT * sc;
                        visY += fastCos(phase * 1.55f - jellyRowT * 3.0f + strandPh) * 0.80f * jellyRowT * sc;
                    }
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
                const float fBaseSy = hasKeystone ? (float(halfSrcHArt) + float(relYArt) * float(colStepYQ8[ci]) * (1.0f / 256.0f)) : baseSy;
                const float fSy = fBaseSy - visY;
                if (fSx < 0.0f || fSx >= fSrcW || fSy < 0.0f || fSy >= fSrcH) continue;
                const uint32_t packed = srcPix[int(fSy) * srcW + int(fSx)];
                if (packed >= 0x10000u) {
                    if (litOn) blendSrcPixelSDF3D(dstRow[screenX], packed, rMap, gMap, bMap, sdf, colShade[ci]);
                    else blendSrcPixel(dstRow[screenX], packed, rMap, gMap, bMap);
                }
            }
        }
    } else if (useCache) {
        // Ultra-fast internal-SRAM path (v30.0: per-pixel 2D-SDF 3D normal shading + keystone 3D perspective + S-turn!)
        const float invW = 1.0f / float(width);
        const float waveAmp = (reaction > 0 ? 1.75f : 1.25f) * effortAmp;
        const float yScale = float(cachedH) / float(height);
        for (int dx = 0; dx < clampedW; ++dx) {
            const float u = (dx + .5f) * invW;
            const float tail = direction >= 0 ? 1.0f - u : u;
            const float su = 1.0f - tail;
            const float tNorm = hoverSwimmer ? clampf((tail - 0.72f) / 0.28f, 0.0f, 1.0f)
                                             : clampf((tail - 0.40f) / 0.60f, 0.0f, 1.0f);
            const float wave = tNorm > 0.0f
                ? (fastSin(phase * (hoverSwimmer ? 2.5f : 1.0f) + tNorm * 4.8f) * tNorm * waveAmp +
                   whipKick * tNorm * tNorm * 2.5f)
                : 0.0f;
            const float turnArcY = turnAmt > 0.04f ? (-turnAmt * (0.5f - su) * (0.5f - su) * 3.4f) : 0.0f;
            const float sh = (wave + turnArcY + (u - 0.5f) * pitch * width) * yScale;
            colTmpA[dx] = int16_t(sh >= 0 ? sh + 0.5f : sh - 0.5f);
            float suSample = su;
            if (zTailSwimmer && su < 0.38f) {
                const float tZ = (0.38f - su) / 0.38f;
                suSample = clampf(su + zTailSquash * tZ * 0.22f, 0.0f, 0.999f);
            }
            if (turnAmt > 0.04f) {
                suSample = clampf(suSample - turnAmt * 0.34f * su * (1.0f - su) * (su - 0.5f), 0.0f, 0.999f);
            }
            const int sx = std::min(int(suSample * float(cachedW)), cachedW - 1);
            colTmpB[dx] = int16_t(sx);
            int8_t csh = 0;
            if (litOn && zTailSwimmer && su < 0.42f) {
                const float tS = (0.42f - su) / 0.42f;
                csh = static_cast<int8_t>(clampf(fastSin(phase * 1.15f + tS * 2.6f) * tS * 2.8f, -3.0f, 3.0f));
            }
            colShade[dx] = csh;
            if (hasKeystone) {
                const float colGrow = clampf(1.0f + effPersp * (su - 0.5f) * 1.15f, 0.76f, 1.26f);
                colStepYQ8[dx] = int16_t((yScale / colGrow) * 256.0f + 0.5f);
            }
        }
        const int halfHC = height >> 1;
        const int halfSrcHC = cachedH >> 1;
        for (int dy = -yPadKey; dy < height + yPadKey; ++dy) {
            const int screenY = top + dy;
            if (screenY < 26 || screenY >= H) continue;
            const int baseSy = (height == cachedH) ? dy : int((dy + 0.5f) * yScale);
            const int relYC = dy - halfHC;
            uint16_t *dstRow = p + screenY * W;
            if (litOn) {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int rowY = hasKeystone ? (halfSrcHC + ((relYC * int(colStepYQ8[dx])) >> 8)) : baseSy;
                    const int sy = rowY - colTmpA[dx];
                    if (unsigned(sy) >= unsigned(cachedH)) continue;
                    const uint32_t packed = cachedPixels[sy * cachedW + colTmpB[dx]];
                    if (packed >= 0x10000u) blendSrcPixelSDF3D(dstRow[screenX], packed, rMap, gMap, bMap, sdf, colShade[dx]);
                }
            } else {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int rowY = hasKeystone ? (halfSrcHC + ((relYC * int(colStepYQ8[dx])) >> 8)) : baseSy;
                    const int sy = rowY - colTmpA[dx];
                    if (unsigned(sy) >= unsigned(cachedH)) continue;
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
            const float su = 1.0f - tail;
            const float tNorm = hoverSwimmer ? clampf((tail - 0.72f) / 0.28f, 0.0f, 1.0f)
                                             : clampf((tail - 0.40f) / 0.60f, 0.0f, 1.0f);
            const float wave = tNorm > 0.0f
                ? (fastSin(phase * (hoverSwimmer ? 2.5f : 1.0f) + tNorm * 4.8f) * tNorm * waveAmp +
                   whipKick * tNorm * tNorm * 2.5f)
                : 0.0f;
            const float turnArcY = turnAmt > 0.04f ? (-turnAmt * (0.5f - su) * (0.5f - su) * 3.4f) : 0.0f;
            const float sh = (wave + turnArcY + (u - 0.5f) * pitch * width) * yScale;
            colTmpA[dx] = int16_t(sh >= 0 ? sh + 0.5f : sh - 0.5f);
            float suSample = su;
            if (zTailSwimmer && su < 0.38f) {
                const float tZ = (0.38f - su) / 0.38f;
                suSample = clampf(su + zTailSquash * tZ * 0.22f, 0.0f, 0.999f);
            }
            if (turnAmt > 0.04f) {
                suSample = clampf(suSample - turnAmt * 0.34f * su * (1.0f - su) * (su - 0.5f), 0.0f, 0.999f);
            }
            const int sourceX = std::min(int(suSample * float(sprite.width)), int(sprite.width) - 1);
            colTmpB[dx] = int16_t(sourceX);
            int8_t csh = 0;
            if (litOn && zTailSwimmer && su < 0.42f) {
                const float tS = (0.42f - su) / 0.42f;
                csh = static_cast<int8_t>(clampf(fastSin(phase * 1.15f + tS * 2.6f) * tS * 2.8f, -3.0f, 3.0f));
            }
            colShade[dx] = csh;
            if (hasKeystone) {
                const float colGrow = clampf(1.0f + effPersp * (su - 0.5f) * 1.15f, 0.76f, 1.26f);
                colStepYQ8[dx] = int16_t((yScale / colGrow) * 256.0f + 0.5f);
            }
        }
        const int halfHR = height >> 1;
        const int halfSrcHR = int(sprite.height) >> 1;
        for (int dy = -yPadKey; dy < height + yPadKey; ++dy) {
            const int screenY = top + dy;
            if (screenY < 26 || screenY >= H) continue;
            const int baseSy = int((dy + 0.5f) * yScale);
            const int relYR = dy - halfHR;
            uint16_t *dstRow = p + screenY * W;
            if (litOn) {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int rowY = hasKeystone ? (halfSrcHR + ((relYR * int(colStepYQ8[dx])) >> 8)) : baseSy;
                    const int sourceY = rowY - colTmpA[dx];
                    if (unsigned(sourceY) >= unsigned(sprite.height)) continue;
                    const uint32_t packed = sprite.pixels[sourceY * sprite.width + colTmpB[dx]];
                    if (packed >= 0x10000u) blendSrcPixelSDF3D(dstRow[screenX], packed, rMap, gMap, bMap, sdf, colShade[dx]);
                }
            } else {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int rowY = hasKeystone ? (halfSrcHR + ((relYR * int(colStepYQ8[dx])) >> 8)) : baseSy;
                    const int sourceY = rowY - colTmpA[dx];
                    if (unsigned(sourceY) >= unsigned(sprite.height)) continue;
                    const uint32_t packed = sprite.pixels[sourceY * sprite.width + colTmpB[dx]];
                    if (packed >= 0x10000u) blendSrcPixel(dstRow[screenX], packed, rMap, gMap, bMap);
                }
            }
        }
    }

    // v33.0 Starlight Jellyfish Luminous 3D Glass-Bell Inner Core (3D Parallax) + Wet Specular Crescent + Twinkling Stardust!
    if (id == 14 && camoAmt < 0.25f && width >= 14 && height >= 16) {
        const float jPulse = clampf(0.55f + 0.45f * fastSin(phase * 1.55f) + std::max(0.0f, jellySquish) * 2.6f, 0.25f, 1.25f);
        const int coreX = drawX - int(jellyOrbit * float(width) * 0.13f);
        const int coreY = drawY - int(float(height) * 0.22f) + int(fabsf(jellyOrbit) * 1.3f);
        const uint16_t coreGlow = applyTint(rgb(255, 240, 178), rMap, gMap, bMap);
        const uint16_t coreStar = applyTint(rgb(255, 254, 242), rMap, gMap, bMap);
        const uint16_t bellSpec = applyTint(rgb(244, 252, 255), rMap, gMap, bMap);
        const unsigned cgA = std::min(9u, static_cast<unsigned>(clampf((4.5f + (litOn ? lit->nightAmt * 2.5f : 0.0f)) * jPulse, 2.0f, 9.0f)));
        if (coreX >= 4 && coreX < W - 4 && coreY >= 29 && coreY < H - 4) {
            // Soft bioluminescent 4-petal starlight clover heart deep inside the translucent bell!
            blendEllipse(p, coreX, coreY, std::max(2, width / 6), std::max(2, height / 10), coreGlow, cgA);
            blendPixel(p[coreY * W + coreX], coreStar, std::min(15u, cgA + 5u));
            blendPixel(p[coreY * W + (coreX - 2)], coreGlow, cgA);
            blendPixel(p[coreY * W + (coreX + 2)], coreGlow, cgA);
            blendPixel(p[(coreY - 2) * W + coreX], coreGlow, cgA);
            blendPixel(p[(coreY + 2) * W + coreX], coreGlow, cgA);
        }
        // Wet pearlescent glass-dome upper specular crescent shifting subtly with 3D bell orbit!
        const int spX = drawX - int(float(width) * 0.16f) - int(jellyOrbit * 2.4f);
        const int spY = drawY - int(float(height) * 0.34f);
        if (spX >= 3 && spX < W - 3 && spY >= 28 && spY < H - 3) {
            blendEllipse(p, spX, spY, std::max(2, width / 8), std::max(1, height / 16), bellSpec, 9u);
            blendPixel(p[spY * W + spX], coreStar, 13u);
        }
        // Two delicate twinkling stardust motes orbiting gently beside the starlight bell!
        for (int m = 0; m < 2; ++m) {
            const float mAng = phase * (m == 0 ? 1.1f : -0.95f) + float(m) * 3.14f;
            const int mx = drawX + int(fastCos(mAng) * float(width) * 0.44f);
            const int my = drawY - int(float(height) * 0.18f) + int(fastSin(mAng * 1.4f) * float(height) * 0.14f);
            const float tw = 0.5f + 0.5f * fastSin(phase * 3.4f + float(m) * 2.2f);
            if (tw > 0.35f && mx >= 2 && mx < W - 2 && my >= 28 && my < H - 2) {
                const unsigned ma = static_cast<unsigned>(clampf(tw * 12.0f, 3.0f, 12.0f));
                blendPixel(p[my * W + mx], coreStar, ma);
                if (tw > 0.72f) {
                    blendPixel(p[my * W + (mx - 1)], coreGlow, ma / 2u);
                    blendPixel(p[my * W + (mx + 1)], coreGlow, ma / 2u);
                }
            }
        }
    }

    // v30.0 Dynamic Breathing 3D Gill-Cover Micro-Shadow on close foreground/mid fish (organic living anatomy!)
    if (litOn && size >= 0.86f && fabsf(turnScaleX) > 0.62f && puffAmt < 0.15f && camoAmt < 0.25f &&
        fabsf(effRoll) < 0.15f && id != 14 && id != 16 && id != 10 && id != 17 && id != 20 && width >= 22 && height >= 14) {
        const float gillFlex = fastSin(breathePhase) * 0.75f;
        const float gillU = direction >= 0 ? 0.64f : 0.36f;
        const int gx = left + int(gillU * float(width) - float(direction) * gillFlex);
        const int gy = top + int(0.56f * float(height)) + int((gillU - 0.5f) * pitch * float(width));
        const int halfG = std::max(1, std::min(3, height / 9));
        const unsigned gillA = (lit->depthZ >= 0.68f) ? 5u : 3u;
        const uint16_t gillHi = lit->nightAmt > 0.45f ? rgb(196, 232, 255) : rgb(255, 252, 236);
        for (int oy = -halfG; oy <= halfG; ++oy) {
            const int curveX = (std::abs(oy) == halfG) ? direction : 0;
            const int px = gx + curveX;
            const int py = gy + oy;
            if (px >= 2 && px < W - 2 && py >= 27 && py < H - 2) {
                blendPixel(p[py * W + px], lit->shadeCol, gillA);
                blendPixel(p[py * W + px + direction], gillHi, std::max(1u, gillA / 2u));
            }
        }
    }

    // v29.9 Expressive Near-Side Translucent Curved Fan Pectoral Fin + Subtle Flank Self-Shadow!
    if (id == 18 && fabsf(turnScaleX) > 0.44f) {
        const float flap = fastSin(phase * 6.8f);
        const int fx = left + int((direction >= 0 ? 0.56f : 0.44f) * width) - direction * int(flap * 1.6f);
        const int fy = top + int(0.60f * height) + int(fastCos(phase * 6.8f) * 1.4f);
        if (fx >= 3 && fx < W - 3 && fy >= 28 && fy < H - 3) {
            if (litOn) blendEllipse(p, fx - direction, fy + 1, 3, 2, lit->shadeCol, 4u);
            blendEllipse(p, fx, fy, 3, 2, applyTint(rgb(138, 102, 62), rMap, gMap, bMap), 9u);
            blendEllipse(p, fx, fy, 2, 1, applyTint(rgb(255, 248, 206), rMap, gMap, bMap), 14u);
        }
    } else if (size >= 0.70f && fabsf(turnScaleX) > 0.44f && puffAmt < 0.25f && fabsf(effRoll) < 0.12f && hasPairedPecFin) {
        const bool hovering = (swimEffort < 0.38f || napPose > 0.25f || reaction > 0.2f);
        const float pFreq = hovering ? 5.0f : 2.6f;
        const float pAmp = hovering ? 1.9f : 0.8f;
        const float tuckBack = swimEffort > 0.62f ? 2.2f : 0.0f;
        const float flap = fastSin(phase * pFreq);
        const int fx = left + int((direction >= 0 ? 0.56f : 0.44f) * width) - direction * int(tuckBack + flap * pAmp);
        const int fy = top + int(0.62f * height) + int(fastCos(phase * pFreq) * (hovering ? 1.4f : 0.6f));
        if (fx >= 4 && fx < W - 4 && fy >= 28 && fy < H - 4) {
            const int rx = (id == 7 || id == 5) ? 2 : (size >= 0.92f ? 4 : 3);
            const int ry = hovering ? 2 : 1;
            if (litOn) blendEllipse(p, fx - direction, fy + 1, rx, ry + 1, lit->shadeCol, 4u);
            blendEllipse(p, fx, fy, rx, ry + 1, applyTint(ink, rMap, gMap, bMap), 5u);
            blendEllipse(p, fx, fy, std::max(1, rx - 1), ry, applyTint(species[id].fins, rMap, gMap, bMap), 11u);
            const int leadX = fx + direction * std::max(1, rx - 1);
            if (leadX >= 0 && leadX < W) {
                blendPixel(p[fy * W + leadX], applyTint(rgb(252, 254, 248), rMap, gMap, bMap), litOn ? (lit->nightAmt > 0.45f ? 5u : 9u) : 8u);
            }
        }
    }

    // Full 22-species Expressive Dynamic Eyes (v29.9: stays alive during 3/4 turn with subtle spherical cheek perspective!)
    if (species[id].eyeU > 0.0f && fabsf(turnScaleX) > 0.48f && camoAmt < 0.45f) {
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
        // v32.0 Clean 3/4 Near-Turn & Curious Glass-Peek Far Eye (bilateral fish only; NEVER slaps stray dots on Turtle/Seadragon/Seahorse!)
        if (sp.eye2U <= 0.0f && fish3d::FrontSpecs[id].enabled && puffAmt < 0.25f && fabsf(effRoll) < 0.26f) {
            const float nearTurnPeek = (turnSide >= 0 && turnAmt > 0.20f) ? clampf((turnAmt - 0.20f) / 0.50f, 0.0f, 1.0f) : 0.0f;
            const float frontFaceAmt = glassPeek ? std::max(nearTurnPeek, 0.82f) : nearTurnPeek;
            if (frontFaceAmt > 0.12f && width >= 12) {
                const float farXOff = float(direction) * (float(width) * (0.41f - frontFaceAmt * 0.05f)) + headShiftX;
                const float farYOff = (sp.eyeV - 0.5f) * float(height) + headShiftY + float(direction) * 0.42f * pitch * float(width);
                int fex = 0, fey = 0;
                mapLocalPoint(farXOff, farYOff, fex, fey);
                if (fex >= 2 && fex < W - 2 && fey >= 28 && fey < H - 2) {
                    const unsigned fea = static_cast<unsigned>(clampf(frontFaceAmt * 15.0f, 4.0f, 15.0f));
                    if (expr == EyeExpr::Happy || expr == EyeExpr::Blink || expr == EyeExpr::Sleepy) {
                        blendPixel(p[fey * W + fex], eyeInk, fea);
                        blendPixel(p[fey * W + (fex - direction)], eyeInk, fea * 3u / 4u);
                    } else {
                        blendPixel(p[fey * W + fex], eyeInk, fea);
                        blendPixel(p[(fey + 1) * W + fex], eyeInk, fea * 3u / 4u);
                        if (frontFaceAmt > 0.35f) blendPixel(p[(fey - 1) * W + fex], whiteCol, std::min(15u, fea));
                    }
                    if ((showBlush || glassPeek) && fey + 2 < H - 1) {
                        blendPixel(p[(fey + 2) * W + fex], blushCol, fea * 2u / 3u);
                    }
                    if (frontFaceAmt > 0.38f && eatOpen <= 0.14f && chewRem <= 0.02f) {
                        int fmx = 0, fmy = 0;
                        mapLocalPoint(float(direction) * float(width) * 0.34f + headShiftX,
                                      (sp.mouthV - 0.5f) * float(height) + headShiftY, fmx, fmy);
                        if (fmx >= 2 && fmx < W - 2 && fmy >= 28 && fmy < H - 2) {
                            const uint16_t fPink = applyTint(rgb(255, 158, 168), rMap, gMap, bMap);
                            blendEllipse(p, fmx, fmy, 1, 1, eyeInk, fea * 3u / 4u);
                            blendPixel(p[fmy * W + fmx], fPink, fea);
                        }
                    }
                }
            }
        }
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
    if (isPuffer(id) && puffAmt > .08f) {
        fish3d::drawPufferSpines3D(p, drawX, drawY, std::max(5.0f, width * 0.40f), std::max(5.0f, height * 0.40f),
                                   puffAmt, resolvedYaw, clampf(-rawPitch * 1.2f, -0.35f, 0.35f), effRoll, true,
                                   rMap, gMap, bMap, lit);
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
    if (id == 5 && size >= 0.72f) {
        // v32.0 Fancy Guppy Iridescent Gossamer Silk Shimmer Trailing Its Billowing Mosaic Fan Tail!
        const int tailCenterX = drawX - direction * (width * 2 / 5);
        const float wTop = fastSin(phase * 1.85f + 4.4f) * 2.8f * size;
        const float wBot = fastSin(phase * 1.85f + 5.7f) * 2.8f * size;
        const uint16_t silkGold = applyTint(rgb(255, 232, 152), rMap, gMap, bMap);
        const uint16_t silkAqua = applyTint(rgb(154, 236, 255), rMap, gMap, bMap);
        const uint16_t silkRose = applyTint(rgb(255, 192, 174), rMap, gMap, bMap);
        const int sx0 = tailCenterX - direction * 2;
        const int sy0 = drawY - int(height * 0.26f) + int(wTop);
        const int sy1 = drawY + int(height * 0.24f) + int(wBot);
        if (sx0 >= 3 && sx0 < W - 3) {
            if (sy0 >= 28 && sy0 < H - 3) blendEllipse(p, sx0, sy0, 2, 1, silkGold, reaction > 0 ? 11u : 6u);
            if (sy1 >= 28 && sy1 < H - 3) blendEllipse(p, sx0, sy1, 2, 1, silkAqua, reaction > 0 ? 11u : 6u);
            const int sxMid = tailCenterX - direction * (4 + int(fastCos(phase * 2.6f) * 1.5f));
            const int syMid = drawY + int(fastSin(phase * 2.3f + 2.0f) * 3.0f);
            if (sxMid >= 2 && sxMid < W - 2 && syMid >= 28 && syMid < H - 2) {
                blendPixel(p[syMid * W + sxMid], silkRose, reaction > 0 ? 12u : 8u);
            }
        }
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
    // Output exact forehead hat anchor tracking rigid climb pitch, roll, 3D plump turnaround & hops!
    if (outHatX && outHatY && id < TotalSpeciesCount) {
        const auto &anc = speciesHatAnchors[id];
        const float du = anc.hatU - 0.5f;
        const float lxH = du * float(width) * float(direction);
        const float lyH = (anc.hatV - 0.5f) * float(height) + ((id == 14) ? 0.0f : (du * pitch * float(width)));
        if (fabsf(effRoll) > 0.025f) {
            *outHatX = drawX + int(roundf(lxH * cosRoll - lyH * sinRoll));
            *outHatY = std::max(9, drawY + int(roundf(lxH * sinRoll + lyH * cosRoll)) - 1);
        } else {
            *outHatX = drawX + int(roundf(lxH));
            *outHatY = std::max(9, drawY + int(roundf(lyH)) - 1);
        }
    }
}

static inline uint16_t tintHatPixel(uint16_t col,
                                    const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                    uint16_t fogCol, unsigned fogA16) {
    col = applyTint(col, rMap, gMap, bMap);
    if (fogA16 > 0u) blendPixel(col, fogCol, fogA16);
    return col;
}

static void drawMiniCrown(uint16_t *p, int cx, int cy, unsigned alpha16 = 16u,
                          const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                          uint16_t fogCol = 0, unsigned fogA16 = 0u) {
    if (alpha16 == 0u) return;
    // v28.0 / v29.7 Plush storybook crayon 13x8 Royal Jewel Crown with night/sunset tint & 3D water fog!
    static constexpr const char *crown[8] = {
        ".oo..ooo..oo.",
        "o*o.o#*#o.o*o",
        "o#loo###ool#o",
        "o##l#####l##o",
        "o#b##r*r##b#o",
        "o#b##rrr##b#o",
        "odddddddddddo",
        ".ooooooooooo.",
    };
    const int left = cx - 6, top = cy - 5;
    for (int r = 0; r < 8; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 13; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = crown[r][c];
            if (ch == '.') continue;
            uint16_t col = ch == 'o' ? rgb(54, 42, 68)
                         : ch == '*' ? rgb(255, 254, 242)
                         : ch == 'l' ? rgb(255, 244, 148)
                         : ch == 'd' ? rgb(214, 146, 38)
                         : ch == 'r' ? rgb(238, 68, 94)
                         : ch == 'b' ? rgb(78, 208, 236) : rgb(252, 202, 68);
            col = tintHatPixel(col, rMap, gMap, bMap, fogCol, fogA16);
            if (alpha16 >= 16u) p[py * W + px] = col;
            else blendPixel(p[py * W + px], col, alpha16);
        }
    }
}

static void drawMiniSantaHat(uint16_t *p, int cx, int cy, bool flipLeft = false, unsigned alpha16 = 16u,
                             const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                             uint16_t fogCol = 0, unsigned fogA16 = 0u) {
    if (alpha16 == 0u) return;
    // v26.1 / v29.7 Plush curved-cone 15x11 storybook crayon Santa hat with night/sunset tint & 3D water fog!
    // Base faces RIGHT (drooping velvet cone & plump pom-pom trail gracefully LEFT behind the swimming fish);
    // flipLeft=true mirrors horizontally when the fish swims LEFT!
    static constexpr const char *hat[11] = {
        "......oooo.....",
        "....oo#ll#o....",
        "...o##l###lo...",
        "..o##r####l#o..",
        ".oo#oo#####l#o.",
        "o*wwo.or####r#o",
        "o*wso.o####rr#o",
        ".ooo.o*w*w*w*wo",
        "....owwwwwwwwwo",
        "....oswswswswso",
        ".....ooooooooo.",
    };
    const int top = cy - 8;
    for (int r = 0; r < 11; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 15; ++c) {
            const char ch = hat[r][c];
            if (ch == '.') continue;
            // Fur cuff spans cols 4..14 (center col 9), so col 9 aligns directly over forehead cx!
            const int px = cx + (flipLeft ? (9 - c) : (c - 9));
            if (px < 0 || px >= W) continue;
            uint16_t col = ch == 'o' ? rgb(52, 34, 58)
                         : ch == '*' ? rgb(255, 255, 255)
                         : ch == 'w' ? rgb(254, 248, 238)
                         : ch == 's' ? rgb(216, 210, 224)
                         : ch == 'l' ? rgb(255, 118, 108)
                         : ch == 'r' ? rgb(172, 24, 42) : rgb(228, 44, 56);
            col = tintHatPixel(col, rMap, gMap, bMap, fogCol, fogA16);
            if (alpha16 >= 16u) p[py * W + px] = col;
            else blendPixel(p[py * W + px], col, alpha16);
        }
    }
}

static void drawMiniPinkBow(uint16_t *p, int cx, int cy, unsigned alpha16 = 16u,
                            const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                            uint16_t fogCol = 0, unsigned fogA16 = 0u) {
    if (alpha16 == 0u) return;
    // v28.0 / v29.7 Plush Silk 15x8 Pink Bow with night/sunset tint & 3D water fog!
    static constexpr const char *bow[8] = {
        "..ooo.....ooo..",
        ".o#lloo.ooll#o.",
        "o###l#ooo#l###o",
        "o##dd#o*o#dd##o",
        ".o###ooooo###o.",
        "..ooo#o.o#ooo..",
        "....o#o.o#o....",
        ".....o...o.....",
    };
    const int left = cx - 7, top = cy - 5;
    for (int r = 0; r < 8; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 15; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = bow[r][c];
            if (ch == '.') continue;
            uint16_t col = ch == 'o' ? rgb(64, 38, 68)
                         : ch == '*' ? rgb(255, 250, 242)
                         : ch == 'l' ? rgb(255, 204, 228)
                         : ch == 'd' ? rgb(206, 74, 130) : rgb(248, 124, 174);
            col = tintHatPixel(col, rMap, gMap, bMap, fogCol, fogA16);
            if (alpha16 >= 16u) p[py * W + px] = col;
            else blendPixel(p[py * W + px], col, alpha16);
        }
    }
}

static void drawMiniPirateHat(uint16_t *p, int cx, int cy, bool flipLeft = false, unsigned alpha16 = 16u,
                              const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                              uint16_t fogCol = 0, unsigned fogA16 = 0u) {
    if (alpha16 == 0u) return;
    // v28.0 / v29.7 Captain Tricorne 15x8 Pirate Hat with night/sunset tint & 3D water fog!
    static constexpr const char *hat[8] = {
        ".oo..ooooo.....",
        "ofrooo###ooo...",
        ".ofr##*#*##oo..",
        "..oo###*####o..",
        ".o####*#*####o.",
        "o#############o",
        "oggggglglgggggo",
        ".ooooooooooooo.",
    };
    const int top = cy - 5;
    for (int r = 0; r < 8; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 15; ++c) {
            const char ch = hat[r][c];
            if (ch == '.') continue;
            const int px = cx + (flipLeft ? (7 - c) : (c - 7));
            if (px < 0 || px >= W) continue;
            uint16_t col = ch == 'o' ? rgb(28, 32, 52)
                         : ch == '*' ? rgb(254, 250, 238)
                         : ch == 'g' ? rgb(244, 196, 74)
                         : ch == 'l' ? rgb(255, 242, 164)
                         : ch == 'f' ? rgb(238, 72, 78)
                         : ch == 'r' ? rgb(178, 34, 48) : rgb(58, 64, 96);
            col = tintHatPixel(col, rMap, gMap, bMap, fogCol, fogA16);
            if (alpha16 >= 16u) p[py * W + px] = col;
            else blendPixel(p[py * W + px], col, alpha16);
        }
    }
}

static void drawMiniSprout(uint16_t *p, int cx, int cy, unsigned alpha16 = 16u,
                           const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                           uint16_t fogCol = 0, unsigned fogA16 = 0u) {
    if (alpha16 == 0u) return;
    // v28.0 / v29.7 Dewdrop Twin-Leaf 13x8 Baby Sprout with night/sunset tint & 3D water fog!
    static constexpr const char *sp[8] = {
        ".oooo...oooo.",
        "o*ll#o.o#ll#o",
        "o###l#o#l###o",
        ".o##ddoddd#o.",
        "..ooooosooo..",
        ".....oso.....",
        ".....oso.....",
        "......o......",
    };
    const int left = cx - 6, top = cy - 5;
    for (int r = 0; r < 8; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 13; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = sp[r][c];
            if (ch == '.') continue;
            uint16_t col = ch == 'o' ? rgb(36, 64, 54)
                         : ch == '*' ? rgb(255, 255, 255)
                         : ch == 'l' ? rgb(198, 248, 136)
                         : ch == 'd' ? rgb(68, 162, 88)
                         : ch == 's' ? rgb(94, 178, 92) : rgb(110, 210, 114);
            col = tintHatPixel(col, rMap, gMap, bMap, fogCol, fogA16);
            if (alpha16 >= 16u) p[py * W + px] = col;
            else blendPixel(p[py * W + px], col, alpha16);
        }
    }
}

static void drawFishHat(uint16_t *p, int cx, int cy, uint8_t style, bool isChristmas, bool flipLeft = false, unsigned alpha16 = 16u,
                        const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                        uint16_t fogCol = 0, unsigned fogA16 = 0u) {
    if (style == 4 || alpha16 == 0u) return; // None (kept at index 4 for 100% NVS save compatibility!)
    if (style == 1) drawMiniPinkBow(p, cx, cy, alpha16, rMap, gMap, bMap, fogCol, fogA16);
    else if (style == 2) drawMiniPirateHat(p, cx, cy, flipLeft, alpha16, rMap, gMap, bMap, fogCol, fogA16);
    else if (style == 3) drawMiniSprout(p, cx, cy, alpha16, rMap, gMap, bMap, fogCol, fogA16);
    else if (style == 5 || (style == 0 && isChristmas)) drawMiniSantaHat(p, cx, cy, flipLeft, alpha16, rMap, gMap, bMap, fogCol, fogA16);
    else drawMiniCrown(p, cx, cy, alpha16, rMap, gMap, bMap, fogCol, fogA16);
}

// v26.1 Computes the exact forehead-crown pixel where a fish wears its Santa hat / crown / bow,
// tracking species head geometry, turnaround foreshortening, bobbing, puffing & swim pitch!
static void computeFishHatAnchor(uint8_t spId, int x, int y, float size, float phase,
                                 float puff, float facing, float smoothPitch, float hop,
                                 int &outX, int &outY) {
    if (spId >= TotalSpeciesCount) { outX = x; outY = y - 10; return; }
    const auto &sprite = fish_sprites::sprites[spId];
    const auto &anc = speciesHatAnchors[spId];
    const int dir = facing >= 0.0f ? 1 : -1;
    const float af = fastSin(clampf(fabsf(facing), 0.0f, 1.0f) * 1.5707963f);
    const float turnAmt = (spId == 14) ? 0.0f : clampf(1.0f - af, 0.0f, 1.0f);
    const float puffAmt = isPuffer(spId) ? clampf(puff, 0.0f, 1.55f) : 0.0f;
    const float thickR = fish3d::thickRatio(spId, puffAmt);
    const float turnScaleX = (spId == 14) ? (0.84f + 0.16f * af)
                                          : sqrtf(af * af + thickR * thickR * (1.0f - af * af));
    const float turnPlumpY = (spId == 14) ? 1.0f : (1.0f + 0.10f * turnAmt);
    const int turnDipY = (spId == 14) ? 0 : int(turnAmt * 2.2f);
    const float hopStretch = hop > 0.01f ? fastSin(hop * 3.14159f) * 0.16f : 0.0f;
    const float wF = float(sprite.width) * float(sprite.displayHeight) * size *
                     (1.0f + 0.94f * puffAmt) * (1.0f - hopStretch * 0.6f) * turnScaleX / float(sprite.height);
    const float hF = float(sprite.displayHeight) * size *
                     (1.0f + 0.94f * puffAmt) * turnPlumpY * (1.0f + hopStretch);
    const int swimBob = spId == 14 ? int(fastSin(phase * 1.38f) * 2.8f)
                      : spId == 16 ? int(fastSin(phase * 0.90f) * 2.4f)
                      : spId == 21 ? int(fastSin(phase * 0.95f) * 1.9f)
                      : spId == 10 ? int(fastSin(phase * 1.25f) * 1.8f)
                      : spId == 18 ? int(fastSin(phase * 1.35f) * 1.2f) : 0;
    const float rawPitch = (smoothPitch < 50.0f) ? smoothPitch : 0.0f;
    const float du = anc.hatU - 0.5f;
    const float localX = du * wF * float(dir);
    const float pitchY = (spId == 14) ? 0.0f : (du * rawPitch * wF);
    outX = x + int(roundf(localX));
    outY = std::max(9, y - int(hopStretch * 16.0f) + swimBob + turnDipY +
                       int(roundf((anc.hatV - 0.5f) * hF + pitchY)) - 1);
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
    // v18.0 Subtle anti-burn-in micro-drift (±2px per minute) for 24/7 desk/bedside clocks!
    const int driftX = mins >= 0 ? ((mins % 5) - 2) : 0;
    const int driftY = mins >= 0 ? (((mins / 5) % 5) - 2) : 0;
    const int x0 = 100 + driftX; // Total width = 22+7+22+18+22+7+22 = 120 -> dead-center x=100..220!
    // v20.0 Top-of-the-Hour Desk Clock Shimmer Ripple (gentle expanding golden-silver ring during HH:00!)
    if (mins >= 0 && (mins % 60) == 0) {
        const float hp = fmodf(scene.time * 0.44f, 1.0f);
        const unsigned ha = static_cast<unsigned>(clampf((1.0f - hp) * 6.0f, 1.0f, 5.0f));
        const uint16_t hCol = warmAmberNight ? rgb(255, 214, 134) : rgb(255, 250, 216);
        if (sty == BigClockStyle::AnalogDial) {
            const int rRing = 52 + int(hp * 16.0f);
            const int hcx = W / 2 + driftX, hcy = 104 + driftY;
            for (int a = 0; a < 90; ++a) {
                const float ang = float(a) * (6.2831853f / 90.0f);
                const int rx = hcx + int(fastCos(ang) * float(rRing) + 0.5f);
                const int ry = hcy + int(fastSin(ang) * float(rRing) + 0.5f);
                if (rx >= 1 && rx < W - 1 && ry >= 1 && ry < H - 1) blendPixel(p[ry * W + rx], hCol, ha + 2u);
            }
        } else {
            blendEllipse(p, W / 2 + driftX, baseY + 24 + driftY,
                         66 + int(hp * 22.0f), 26 + int(hp * 10.0f), hCol, ha);
        }
    }

    if (sty == BigClockStyle::AnalogDial) {
        // v12.0/v17.0 Translucent Submerged Scandinavian Analog Dial (crisp contrast rim over bright themes!)
        const int cx = W / 2 + driftX, cy = 104 + driftY, rad = 50;
        const uint16_t dialTint = warmAmberNight ? rgb(24, 34, 58) : rgb(214, 244, 248);
        const uint16_t rimCol = warmAmberNight ? rgb(255, 212, 142) : rgb(255, 254, 244);
        const uint16_t secCol = rgb(252, 132, 116);
        blendEllipse(p, cx, cy, rad + 2, rad + 2, sh, warmAmberNight ? 5u : 4u);
        blendEllipse(p, cx, cy, rad, rad, dialTint, warmAmberNight ? 5u : 4u);
        // Continuous silky-smooth luminous circular glass ring with subtle dark contrast halo
        for (int a = 0; a < 180; ++a) {
            const float ang = float(a) * (6.2831853f / 180.0f);
            const int rx = cx + int(fastCos(ang) * float(rad) + 0.5f);
            const int ry = cy + int(fastSin(ang) * float(rad) + 0.5f);
            if (rx >= 2 && rx < W - 2 && ry >= 2 && ry < H - 2) {
                blendPixel(p[(ry + 1) * W + (rx + 1)], sh, 7u);
                blendPixel(p[ry * W + rx], rimCol, 12u);
            }
        }
        // 12 pearlescent hour markers (cardinal 12/3/6/9 slightly larger with crisp shadow halo!)
        for (int h = 0; h < 12; ++h) {
            const float ang = float(h) * (6.2831853f / 12.0f) - 1.5707963f;
            const bool card = (h % 3) == 0;
            const int mx = cx + int(fastCos(ang) * float(rad - 7) + 0.5f);
            const int my = cy + int(fastSin(ang) * float(rad - 7) + 0.5f);
            blendEllipse(p, mx + 1, my + 1, card ? 2 : 1, card ? 2 : 1, sh, card ? 8u : 6u);
            blendEllipse(p, mx, my, card ? 2 : 1, card ? 2 : 1, rimCol, card ? 15u : 11u);
        }
        const float curM = mins >= 0 ? float(mins % 60) : 0.0f;
        const float curH = mins >= 0 ? float((mins / 60) % 12) + curM / 60.0f : 10.15f;
        const float curS = fmodf(scene.time, 60.0f);
        auto drawHand = [&](float ang, float len, float tail, uint16_t col, bool thick) {
            const float ca = fastCos(ang), sa = fastSin(ang);
            const int x1 = cx - int(ca * tail + 0.5f), y1 = cy - int(sa * tail + 0.5f);
            const int x2 = cx + int(ca * len + 0.5f), y2 = cy + int(sa * len + 0.5f);
            const int px = fabsf(sa) > 0.5f ? 1 : 0;
            const int py = fabsf(ca) > 0.5f ? 1 : 0;
            // Subtle dark contrast rim behind hands so they pop cleanly over bright Amber sunset & fish!
            line(p, x1 + 1, y1 + 1, x2 + 1, y2 + 1, sh);
            if (thick) {
                line(p, x1 - px, y1 - py, x2 - px, y2 - py, sh);
                line(p, x1 + px + 1, y1 + py + 1, x2 + px + 1, y2 + py + 1, sh);
            }
            line(p, x1, y1, x2, y2, col);
            if (thick) {
                line(p, x1 + px, y1 + py, x2 + px, y2 + py, col);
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
        drawFlipTile(85 + driftX, d0, d1, flipP >= 0.0f && (d0 != o0 || d1 != o1));
        drawFlipTile(169 + driftX, d2, d3, flipP >= 0.0f && (d2 != o2 || d3 != o3));
        const float pulse = 0.55f + 0.45f * sinf(scene.time * 3.14159f);
        const unsigned cA = static_cast<unsigned>(clampf(pulse * 13.0f, 3.0f, 13.0f));
        blendEllipse(p, 160 + driftX, baseY + 13 + driftY, 2, 2, fg, cA);
        blendEllipse(p, 160 + driftX, baseY + 27 + driftY, 2, 2, fg, cA);
    } else {
        drawBigRoundedDigit(p, x0,      baseY + driftY, d0, fg, sh, fgA, shA);
        drawBigRoundedDigit(p, x0 + 29, baseY + driftY, d1, fg, sh, fgA, shA);
        const float pulse = 0.55f + 0.45f * sinf(scene.time * 3.14159f);
        const unsigned cA = static_cast<unsigned>(clampf(pulse * float(fgA), 2.0f, float(fgA)));
        blendEllipse(p, x0 + 61, baseY + 14 + driftY, 2, 2, sh, shA);
        blendEllipse(p, x0 + 61, baseY + 28 + driftY, 2, 2, sh, shA);
        blendEllipse(p, x0 + 60, baseY + 13 + driftY, 2, 2, fg, cA);
        blendEllipse(p, x0 + 60, baseY + 27 + driftY, 2, 2, fg, cA);
        drawBigRoundedDigit(p, x0 + 69, baseY + driftY, d2, fg, sh, fgA, shA);
        drawBigRoundedDigit(p, x0 + 98, baseY + driftY, d3, fg, sh, fgA, shA);
    }

    // Floating translucent sub-row: [Date + Weekday]  [WeatherIcon] [Temp] cleanly centered!
    const auto date = scene.calendarDate();
    const bool hasTemp = scene.hasRealTemp();
    const WeatherKind wk = scene.liveWeatherKind();
    char dateBuf[16]{}, tempBuf[24]{};
    if (date.valid()) {
        snprintf(dateBuf, sizeof(dateBuf), "%02u/%02u %s", unsigned(date.month), unsigned(date.day),
                 weekdayShort(date.year, date.month, date.day));
    }
    if (hasTemp) {
        if (scene.hasDailyTempRange()) {
            snprintf(tempBuf, sizeof(tempBuf), "%d* %d~%d*",
                     int(scene.realTemperatureC()), int(scene.dailyTempMinC()), int(scene.dailyTempMaxC()));
        } else {
            snprintf(tempBuf, sizeof(tempBuf), "%d*C", int(scene.realTemperatureC()));
        }
    }
    if (dateBuf[0] || tempBuf[0]) {
        const int dw = dateBuf[0] ? asciiTextWidth(dateBuf, 1) : 0;
        const int tw = tempBuf[0] ? asciiTextWidth(tempBuf, 1) : 0;
        const int icW = (hasTemp && wk != WeatherKind::Unknown) ? 12 : 0;
        const int gap = (dw && (icW || tw)) ? 10 : 0;
        const int totalW = dw + gap + icW + tw;
        int sx = (W - totalW) / 2;
        const int sy = sty == BigClockStyle::AnalogDial ? 162
                     : (baseY + (sty == BigClockStyle::FlipClock ? 53 : 49));
        blendEllipse(p, W / 2, sy + 3, totalW / 2 + 14, 8, sh, warmAmberNight ? 7u : 6u);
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
    // Minimal bedside battery / active-charging capsule on BigClock (vanishes cleanly at 100% USB!)
    const int batPctNow = int(scene.batteryPercentHint());
    const bool chargingPill = scene.isUsbPoweredHint() && batPctNow >= 0 && batPctNow < 100;
    const bool batteryPill = !scene.isUsbPoweredHint() && batPctNow >= 0;
    if (batteryPill || chargingPill) {
        const int pct = batPctNow;
        char bTxt[10];
        snprintf(bTxt, sizeof(bTxt), "%d%%", pct);
        const int iconW = chargingPill ? 21 : 16;
        const int bw = iconW + 4 + asciiTextWidth(bTxt, 1);
        const int bx = (W - bw) / 2;
        const int by = sty == BigClockStyle::AnalogDial
                     ? ((hasFocusBar || hasBreakBar) ? 189 : 173)
                     : ((hasFocusBar || hasBreakBar) ? (baseY + 78) : (baseY + 63));
        const uint16_t bCol = chargingPill ? rgb(255, 226, 138)
                            : pct <= 18 ? rgb(246, 128, 118)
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
        if (chargingPill) {
            // Subtle warm lightning spark next to battery nub while actively charging (<100%)
            const int lx = bx + 17;
            const uint16_t spark = rgb(255, 246, 188);
            blendPixel(p[(by + 1) * W + (lx + 1)], spark, 14);
            blendPixel(p[(by + 2) * W + lx], spark, 14);
            blendPixel(p[(by + 3) * W + lx], spark, 14);
            blendPixel(p[(by + 3) * W + (lx + 1)], spark, 14);
            blendPixel(p[(by + 4) * W + (lx + 1)], spark, 14);
            blendPixel(p[(by + 5) * W + lx], spark, 14);
        }
        const int tx = bx + iconW + 2;
        drawAsciiText(p, tx + 1, by + 1, bTxt, sh, 1);
        drawAsciiText(p, tx, by, bTxt, bCol, 1);
    }
}

static AQ_IRAM void drawV4Sprite(uint16_t *p, const v4_sprites::Sprite &sp, int cx, int cy,
                         bool flipX, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                         uint16_t tintCol = 0, unsigned tintMix16 = 0) {
    if (!p || !sp.pixels) return;
    const int w = sp.width, h = sp.height;
    const int left = cx - w / 2, top = cy - h / 2;
    const int dx0 = std::max(0, -left), dx1 = std::min(w, W - left);
    if (dx0 >= dx1) return;
    const uint32_t tMul = tintMix16 ? (packRgb565(tintCol) * tintMix16 + 0x01004008u) : 0u;
    const unsigned tInv = 16u - tintMix16;
    const int step = flipX ? -1 : 1;
    const int sxStart = flipX ? (w - 1 - dx0) : dx0;
    for (int dy = 0; dy < h; ++dy) {
        const int sy = top + dy;
        if (sy < 26 || sy >= H) continue;
        const uint32_t *srcRow = sp.pixels + dy * w;
        uint16_t *dstRow = p + sy * W + left;
        int sx = sxStart;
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

// v29.1/v29.4 Water-Surface Rotated & 3D-Perspective-Scaled Sprite Renderer (allows drawing all the way up
// to y=0 so surface floaters truly ride the live waterline wave, tilt with slope & foreshorten as they slide back!).
static AQ_IRAM void drawV4SpriteSurface(uint16_t *p, const v4_sprites::Sprite &sp, int cx, int cy,
                                        float angle, bool flipX, const uint8_t *rMap, const uint8_t *gMap,
                                        const uint8_t *bMap, float scale = 1.0f) {
    if (!p || !sp.pixels) return;
    const int sw = sp.width, sh = sp.height;
    if (fabsf(angle) <= 0.015f && fabsf(scale - 1.0f) <= 0.015f) {
        const int left = cx - sw / 2, top = cy - sh / 2;
        const int dx0 = std::max(0, -left), dx1 = std::min(sw, W - left);
        if (dx0 >= dx1) return;
        const int step = flipX ? -1 : 1;
        const int sxStart = flipX ? (sw - 1 - dx0) : dx0;
        for (int dy = 0; dy < sh; ++dy) {
            const int py = top + dy;
            if (py < 0 || py >= H) continue;
            const uint32_t *srcRow = sp.pixels + dy * sw;
            uint16_t *dstRow = p + py * W + left;
            int sx = sxStart;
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
                if (alpha == 15u) { dstRow[dx] = src; continue; }
                const unsigned a16 = alpha + (alpha >> 3);
                const uint32_t s = packRgb565(src);
                const uint32_t d = packRgb565(dstRow[dx]);
                const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[dx] = uint16_t(res | (res >> 16));
            }
        }
        return;
    }
    const float sc = clampf(scale, 0.55f, 1.25f);
    const float invSc = 1.0f / sc;
    const float ca = fastCos(angle), sa = fastSin(angle);
    const float halfW = float(sw) * 0.5f, halfH = float(sh) * 0.5f;
    const float sHalfW = halfW * sc, sHalfH = halfH * sc;
    const float absC = fabsf(ca), absS = fabsf(sa);
    const int bx = int(sHalfW * absC + sHalfH * absS + 1.5f);
    const int by = int(sHalfW * absS + sHalfH * absC + 1.5f);
    const int y0 = std::max(0, cy - by), y1 = std::min(H - 1, cy + by);
    const int x0 = std::max(0, cx - bx), x1 = std::min(W - 1, cx + bx);
    for (int py = y0; py <= y1; ++py) {
        const float dy = float(py - cy);
        uint16_t *dstRow = p + py * W;
        for (int px = x0; px <= x1; ++px) {
            const float dx = float(px - cx);
            float lx = (dx * ca + dy * sa) * invSc;
            const float ly = (-dx * sa + dy * ca) * invSc;
            if (flipX) lx = -lx;
            const int sx = int(lx + halfW);
            const int sy = int(ly + halfH);
            if (sx < 0 || sx >= sw || sy < 0 || sy >= sh) continue;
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

// Delicate sunlit/moonlit water meniscus lip hugging the front of floating objects at their true 3D surface depth Z!
static void drawWaterlineMeniscus(uint16_t *p, const uint8_t *syArr, const uint8_t *syBackArr,
                                  int cx, int halfW, float depthZ, uint16_t foamCol,
                                  unsigned alpha16 = 9u, int yOffset = 0) {
    if (halfW <= 0) return;
    const float f = clampf(depthZ, 0.0f, 1.0f);
    const int x0 = std::max(1, cx - halfW);
    const int x1 = std::min(W - 2, cx + halfW);
    for (int x = x0; x <= x1; ++x) {
        const int edgeDist = std::min(x - x0, x1 - x);
        const unsigned a = edgeDist < 3 ? std::max(2u, (alpha16 * unsigned(edgeDist + 1)) / 4u) : alpha16;
        const int ci = std::max(0, std::min(159, x >> 1));
        const int sy = int(float(syBackArr[ci]) + f * float(int(syArr[ci]) - int(syBackArr[ci])) + 0.5f) + yOffset;
        if (sy >= 0 && sy < H) blendPixel(p[sy * W + x], foamCol, a);
        if (sy + 1 >= 0 && sy + 1 < H && edgeDist >= 2) blendPixel(p[(sy + 1) * W + x], foamCol, a / 2u);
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
    const bool hasSway = (swayTip != 0.0f || waveAmp != 0.0f);
    for (int dy = 0; dy < dstH; ++dy) {
        const int sy = top + dy;
        if (sy < 20 || sy >= H || sy > maxBottomY) continue;
        const int srcY = std::min(h - 1, (dy * h) / dstH);
        int rowShift = 0;
        if (hasSway) {
            const float bend = 1.0f - float(dy) * invH; // 0 at root, 1 at top tip
            rowShift = int(swayTip * bend * bend + waveAmp * bend * fastSin(wavePhase + bend * 2.8f) + 0.5f);
        }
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
                                  const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                                  bool skipRightSummerPad = false, float tiltY = 0.0f) {
    (void)rMap; (void)gMap; (void)bMap; (void)skipRightSummerPad; (void)tiltY;
    if (season == 255) return;
    // Note: Spring duckweed, Summer lilypads & Winter frost ice-wafers now ride the live syArr waterline
    // directly after the waterline band (v29.1) so they never sink into midwater or wash out behind sky air!
    if (season == 2) {
        // Autumn (Sep-Nov): 3 warm amber-crimson drifting maple leaves spinning softly underwater!
        const uint16_t mA = night > 0.45f ? rgb(174, 86, 62) : rgb(238, 118, 66);
        const uint16_t mB = night > 0.45f ? rgb(196, 128, 66) : rgb(248, 176, 78);
        for (int i = 0; i < 3; ++i) {
            const float cyc = fmodf(ambientTime * (0.036f + i * 0.008f) + i * 0.34f, 1.0f);
            const int mx = (54 + i * 96 + int(fastSin(ambientTime * 1.4f + i * 2.2f) * 18.0f + slosh * 0.5f) + W) % (W - 24) + 12;
            const int my = 32 + int(cyc * 148.0f);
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
    // v18.0/v19.0 Ultra-Calm Bedside Breathing Micro-Nightlight Mode (3 gentle color tones, tap pearl to cycle!)
    if (pureViewMode == PureViewMode::Nightlight) {
        const float breath = 0.5f + 0.5f * fastSin(time * 0.72f);
        const bool boosted = time < nightlightBoostUntil;
        const uint8_t tone = nightlightTone % 3u; // 0=Warm Amber, 1=Moonlight Blue, 2=Rose Dawn
        const float gx = float(W / 2) + fastSin(time * 0.25f) * 6.0f;
        const float gy = 114.0f + fastCos(time * 0.22f) * 4.0f;
        const float invRx2 = 1.0f / ((118.0f + breath * 18.0f) * (118.0f + breath * 18.0f));
        const float invRy2 = 1.0f / ((88.0f + breath * 14.0f) * (88.0f + breath * 14.0f));
        const float glowAmp = (boosted ? 1.15f : 0.72f) * (0.76f + 0.24f * breath);
        const float gR = tone == 1 ? 36.0f : (tone == 2 ? 82.0f : 74.0f);
        const float gG = tone == 1 ? 66.0f : (tone == 2 ? 44.0f : 50.0f);
        const float gB = tone == 1 ? 96.0f : (tone == 2 ? 68.0f : 24.0f);
        // v21.0 4x Faster 2x2 Bayer Ordered-Dithered Radial Glow (19,200 vs 76,800 evals + velvet-smooth zero RGB565 banding!)
        for (int y = 0; y < H; y += 2) {
            const float f = float(y) * (1.0f / float(H - 1));
            const float baseR = (tone == 2 ? 12.0f : 8.0f) - f * 4.0f;
            const float baseG = 14.0f - f * 7.0f;
            const float baseB = (tone == 1 ? 32.0f : 28.0f) - f * 14.0f;
            const float dy = float(y) + 0.5f - gy;
            const float dy2 = dy * dy * invRy2;
            uint16_t *row0 = p + y * W;
            uint16_t *row1 = row0 + W;
            for (int x = 0; x < W; x += 2) {
                const float dx = float(x) + 0.5f - gx;
                const float d2 = dx * dx * invRx2 + dy2;
                float rF = baseR, gF = baseG, bF = baseB;
                if (d2 < 1.0f) {
                    const float u = 1.0f - d2;
                    const float fall = u * u * glowAmp;
                    rF += gR * fall;
                    gF += gG * fall;
                    bF += gB * fall;
                }
                const int ri = int(rF), gi = int(gF), bi = int(bF);
                const auto dPx = [](int r, int g, int b, int d) -> uint16_t {
                    return rgb(uint8_t(std::max(0, std::min(255, r + d))),
                               uint8_t(std::max(0, std::min(255, g + (d >> 1)))),
                               uint8_t(std::max(0, std::min(255, b + d))));
                };
                row0[x]     = dPx(ri, gi, bi, -3);
                row0[x + 1] = dPx(ri, gi, bi,  2);
                row1[x]     = dPx(ri, gi, bi,  1);
                row1[x + 1] = dPx(ri, gi, bi, -2);
            }
        }
        const uint16_t innerCol = tone == 1 ? rgb(164, 232, 255)
                                : tone == 2 ? rgb(255, 196, 218) : rgb(255, 214, 148);
        const uint16_t coreCol  = tone == 1 ? rgb(222, 248, 255)
                                : tone == 2 ? rgb(255, 232, 242) : rgb(255, 242, 212);
        // Subtle floating translucent glowing pearl core in center of the breathing aura (tap to switch color tone!)
        const int pcx = int(gx + 0.5f), pcy = int(gy + 0.5f);
        blendEllipse(p, pcx, pcy, 16, 16, innerCol, boosted ? 5u : 2u);
        blendEllipse(p, pcx, pcy, 9, 9, coreCol, boosted ? 6u : 3u);
        blendEllipse(p, pcx - 3, pcy - 3, 2, 2, rgb(255, 252, 244), boosted ? 9u : 5u);
        // 2 dreamy ultra-slow glowing moon-jellyfish gliding peacefully across the nightlight
        for (int j = 0; j < 2; ++j) {
            const float cyc = fmodf(ambientTime * (0.018f + j * 0.007f) + j * 0.52f, 1.0f);
            const int jx = 76 + j * 148 + int(fastSin(ambientTime * 0.35f + j * 2.4f) * 26.0f);
            const int jy = H - 22 - int(cyc * float(H - 52));
            drawMoonJellySilhouette(p, jx, jy, ambientTime * 1.4f + j * 1.9f, boosted ? 9u : 6u, j == 0);
        }
        // 8 slow breathing starlight fireflies
        for (int m = 0; m < 8; ++m) {
            const float mp = 0.4f + 0.6f * fastSin(ambientTime * (0.65f + (m % 3) * 0.18f) + float(m) * 1.7f);
            const int mx = (26 + m * 37 + int(fastSin(ambientTime * 0.25f + float(m)) * 12.0f) + W) % W;
            const int my = 38 + ((m * 47 + 160 - int(fmodf(ambientTime * 2.2f, 150.0f))) % 150);
            const unsigned ma = std::max(1u, static_cast<unsigned>(mp * (boosted ? 10.0f : 6.0f)));
            blendEllipse(p, mx, my, 2, 2, innerCol, std::max(1u, ma / 2u));
            blendPixel(p[my * W + mx], rgb(255, 248, 224), ma);
        }
        // Gentle translucent mini HH:MM corner bedside clock with ±2px anti-burn-in drift! (Tap corner to open Clock menu)
        const int mins = currentClockMinutes();
        if (mins >= 0) {
            const int dX = (mins % 5) - 2, dY = ((mins / 5) % 5) - 2;
            char cBuf[16];
            snprintf(cBuf, sizeof(cBuf), "%02d:%02d", (mins / 60) % 24, mins % 60);
            const uint16_t cCol = boosted ? innerCol
                                : (tone == 1 ? rgb(104, 146, 174) : tone == 2 ? rgb(166, 118, 142) : rgb(156, 128, 92));
            drawAsciiText(p, W - 70 + dX, H - 24 + dY, cBuf, cCol, 2);
        }
        if (nightlightToneBannerActive()) {
            const auto &tLbl = tone == 1 ? guide_text::bannerNightTone1
                             : tone == 2 ? guide_text::bannerNightTone2 : guide_text::bannerNightTone0;
            const int hx = (W - int(tLbl.w)) / 2;
            blendEllipse(p, W / 2, 18, int(tLbl.w) / 2 + 11, 8, rgb(14, 22, 38), 10u);
            drawLabel(p, hx, 13, tLbl, coreCol);
        } else if (boosted && (nightlightBoostUntil - time) < 6.1f && (nightlightBoostUntil - time) > 2.5f) {
            // Brief whisper hint only for 3.5s on initial entry into Nightlight; tapping at 2 AM stays blissfully text-free!
            const auto &hLbl = guide_text::bannerNightlightHint;
            const int hx = (W - int(hLbl.w)) / 2;
            blendEllipse(p, W / 2, 18, int(hLbl.w) / 2 + 11, 8, rgb(12, 20, 36), 8u);
            drawLabel(p, hx, 13, hLbl, coreCol);
        }
        if (includeHearts) drawHearts(p);
        return;
    }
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
    const int farPy = int(parallaxY * 6.5f);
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
    // Helper: bake static flat-pose background accents (cloudy veil + golden horizon) into bgCache!
    const auto drawStaticGlassAccents = [&](uint16_t *dst) {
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
            const bool dawnTint = !quiet && isMorningDawnPhase(clockMin);
            const uint32_t horizonPack = packRgb565(dawnTint ? rgb(255, 244, 206) : rgb(255, 206, 174));
            const unsigned ga = static_cast<unsigned>(clampf(warm * (dawnTint ? 3.0f : 3.5f), 1.0f, 4.0f));
            for (int y = 0; y < 68; ++y) {
                const unsigned ra = (y > 38) ? std::max(1u, ga * (68 - y) / 30) : ga;
                blendSpanFast(dst + y * W, 0, W - 1, horizonPack * ra + 0x01004008u, 16u - ra);
            }
        }
        // v33.0 Pre-baked 3-Tier Sculpted 3D Contoured Seabed Terrain (zero runtime CPU cost in bgCache!):
        // Layer 1 (Far Misty Sand Ridge): cool atmospheric teal-hazed recessed sandbanks following sandBackHorizonY(x)
        // Layer 2 (Midground Sculpted Basin): gentle sunlit ridge rim + terraced trough shadow + perspective sand ripples
        // Layer 3 (Foreground Sunlit Beach): warm sunlit golden sand terrace sloping toward the front glass!
        {
            uint8_t backY[160], midY[160], frontY[160];
            int minBackY = 210;
            for (int ci = 0; ci < 160; ++ci) {
                const float wx = float(ci * 2 + 1);
                const int bY = int(sandBackHorizonY(wx) + 0.5f);
                const int mY = int(sandMidSlopeY(wx) + 0.5f);
                const int fY = int(sandFrontLipY(wx) + 0.5f);
                backY[ci] = static_cast<uint8_t>(bY);
                midY[ci] = static_cast<uint8_t>(mY);
                frontY[ci] = static_cast<uint8_t>(fY);
                if (bY < minBackY) minBackY = bY;
            }
            const bool isNightBg = night > 0.45f;
            // Solid misty watercolor far sandbank fill (harmonized per theme & day/night!) so the distant dune
            // rises organically behind the valley with ZERO ghost highlight lines in open water!
            const uint32_t farDuneFill = packRgb565(isNightBg ? rgb(46, 66, 98)
                : tankTheme == TankTheme::Sakura ? rgb(206, 192, 188)
                : tankTheme == TankTheme::Aurora ? rgb(146, 182, 192)
                : tankTheme == TankTheme::Amber  ? rgb(196, 174, 138)
                : rgb(186, 198, 178));
            const uint32_t farDuneCrest = packRgb565(isNightBg ? rgb(66, 92, 128)
                : tankTheme == TankTheme::Sakura ? rgb(224, 212, 204)
                : tankTheme == TankTheme::Aurora ? rgb(176, 212, 218)
                : tankTheme == TankTheme::Amber  ? rgb(216, 196, 158)
                : rgb(212, 222, 200));
            const uint32_t midCrestHi = packRgb565(isNightBg ? rgb(88, 114, 148) : rgb(255, 240, 196));
            const uint32_t midTroughSh = packRgb565(isNightBg ? rgb(26, 44, 74) : rgb(156, 134, 102));
            const uint32_t nearSandWarm = packRgb565(isNightBg ? rgb(72, 94, 128)
                : tankTheme == TankTheme::Sakura ? rgb(252, 226, 204)
                : rgb(255, 236, 184));
            const uint32_t rippleHi = packRgb565(isNightBg ? rgb(96, 122, 156) : rgb(255, 246, 210));
            const uint32_t rippleSh = packRgb565(isNightBg ? rgb(30, 48, 80) : rgb(168, 140, 102));

            for (int y = std::max(190, minBackY); y < H; ++y) {
                uint16_t *row = dst + y * W;
                for (int ci = 0; ci < 160; ++ci) {
                    const int bY = int(backY[ci]);
                    const int mY = int(midY[ci]);
                    const int fY = int(frontY[ci]);
                    if (y < bY) continue;
                    uint32_t tintPack = 0;
                    unsigned a = 0;
                    if (y == bY) {
                        // Soft anti-aliased watercolor dune skyline edge
                        tintPack = farDuneCrest;
                        a = 7u;
                    } else if (y == bY + 1) {
                        // Gently sunlit misty far dune crest
                        tintPack = farDuneCrest;
                        a = 12u;
                    } else if (y < mY - 2) {
                        // Sculpted distant misty sandbank fading smoothly down into the warm basin!
                        const int span = std::max(1, (mY - 2) - (bY + 1));
                        const int d = y - (bY + 1);
                        tintPack = farDuneFill;
                        a = static_cast<unsigned>(std::max(5, 13 - (d * 7) / span));
                    } else if (y < mY) {
                        // Subtle shadow trough separating far dune from midground sand basin!
                        tintPack = midTroughSh;
                        a = 3u;
                    } else if (y <= mY + 1) {
                        // Subtle warm sunlit midground sand terrace crest!
                        tintPack = midCrestHi;
                        a = (y == mY) ? 4u : 2u;
                    } else if (y >= fY) {
                        // Sunlit foreground beach terrace warming softly toward the front glass!
                        const int d = y - fY;
                        if (d == 0) {
                            tintPack = midCrestHi;
                            a = 3u;
                        } else {
                            tintPack = nearSandWarm;
                            a = (d >= 8) ? 3u : 2u;
                        }
                    }
                    if (a > 0u) {
                        const uint32_t blendA = tintPack * a + 0x01004008u;
                        const unsigned invA = 16u - a;
                        const int x0 = ci * 2;
                        for (int k = 0; k < 2; ++k) {
                            const uint32_t dPx = packRgb565(row[x0 + k]);
                            const uint32_t res = ((blendA + dPx * invA) >> 4) & 0x07E0F81Fu;
                            row[x0 + k] = uint16_t(res | (res >> 16));
                        }
                    }
                }
            }
            // Perspective-foreshortened subtle crayon sand ripples (3 gentle undulating ridges: tight in back -> bold in front!)
            static constexpr float ripDepth[3] = {0.28f, 0.62f, 1.05f};
            static constexpr float ripFreq[3] = {1.85f, 1.35f, 0.95f};
            static constexpr float ripPhase[3] = {0.7f, 2.5f, 4.1f};
            for (int r = 0; r < 3; ++r) {
                for (int ci = 2; ci < 158; ++ci) {
                    const float x = float(ci * 2 + 1);
                    const float nx = x * (1.0f / float(W));
                    const float baseY = float(midY[ci]) + (float(frontY[ci] - midY[ci]) * ripDepth[r]);
                    const int ry = int(baseY + fastSin(nx * 6.2831853f * ripFreq[r] + ripPhase[r]) * (1.2f + float(r) * 0.45f) + 0.5f);
                    if (ry < 208 || ry >= H - 2) continue;
                    // Organic broken watercolor stroke (softly fades in/out so it looks hand-painted, never mechanical stripes!)
                    const float env = 0.5f + 0.5f * fastSin(nx * 6.2831853f * (2.2f + float(r) * 0.5f) + float(r) * 1.9f);
                    if (env < 0.36f) continue;
                    const unsigned aHi = (r == 2) ? 3u : 2u;
                    const unsigned aSh = (r == 2) ? 2u : 2u;
                    const uint32_t hiP = rippleHi * aHi + 0x01004008u;
                    const uint32_t shP = rippleSh * aSh + 0x01004008u;
                    const int x0 = ci * 2;
                    for (int k = 0; k < 2; ++k) {
                        uint16_t &topPx = dst[ry * W + x0 + k];
                        const uint32_t r1 = ((hiP + packRgb565(topPx) * (16u - aHi)) >> 4) & 0x07E0F81Fu;
                        topPx = uint16_t(r1 | (r1 >> 16));
                        uint16_t &botPx = dst[(ry + 1) * W + x0 + k];
                        const uint32_t r2 = ((shP + packRgb565(botPx) * (16u - aSh)) >> 4) & 0x07E0F81Fu;
                        botPx = uint16_t(r2 | (r2 >> 16));
                    }
                }
            }
        }
    };
    const bool isDawnPhase = !quiet && warm > 0.04f && isMorningDawnPhase(clockMin);
    const bool tintActive = night > 0.004f || warm > 0.004f || tankTheme != TankTheme::Sunlit;
    const uint8_t wxKey = static_cast<uint8_t>(liveWeather);
    uint8_t redMap[32], greenMap[64], blueMap[32];
    uint8_t fishRedMap[32], fishGreenMap[64], fishBlueMap[32];
    const bool flatReefBake = (bgCache != nullptr && farPx == 0 && farPy == 0);
    if (tintActive) {
        // v22.1 4-Phase Sea-Window Color Temperature:
        // Morning Dawn (06:00-08:30) -> fresh airy champagne-gold mist; Evening Sunset (16:30-19:00) -> warm peach-coral glow!
        const float rScale = (1.0f - .68f * night) * (1.0f + (isDawnPhase ? .11f : .20f) * warm) * thR;
        const float gScale = (1.0f - .52f * night) * (1.0f + (isDawnPhase ? .06f : -.04f) * warm) * thG;
        const float bScale = (1.0f - .28f * night) * (1.0f - (isDawnPhase ? .05f : .24f) * warm) * thB;
        const float rBoost = (isDawnPhase ? 1.8f : 3.2f) * warm + thRAdd * (1.0f - 0.55f * night);
        const float gBoost = (isDawnPhase ? 2.4f : 1.5f) * warm;
        const float bBoost = (isDawnPhase ? 0.6f * warm : 0.0f) + thBAdd * (1.0f - 0.35f * night);
        for (int i = 0; i < 32; ++i) {
            redMap[i] = static_cast<uint8_t>(std::min(31.0f, i * rScale + rBoost + .5f));
            blueMap[i] = static_cast<uint8_t>(std::min(31.0f, i * bScale + bBoost + .5f));
            fishRedMap[i] = static_cast<uint8_t>(std::min(31.0f, i * (1.0f - .34f * night) * (1.0f + (isDawnPhase ? .06f : .10f) * warm) + .5f));
            fishBlueMap[i] = static_cast<uint8_t>(std::min(31.0f, i * (1.0f - .12f * night) * (1.0f - (isDawnPhase ? .03f : .10f) * warm) + .5f));
        }
        for (int i = 0; i < 64; ++i) {
            greenMap[i] = static_cast<uint8_t>(std::min(63.0f, i * gScale + gBoost + .5f));
            fishGreenMap[i] = static_cast<uint8_t>(std::min(63.0f, i * (1.0f - .24f * night) * (1.0f + (isDawnPhase ? .03f : 0.0f) * warm) + .5f));
        }
        if (bgCache) {
            if (fabsf(night - cachedNight) > 0.004f || fabsf(warm - cachedWarm) > 0.004f ||
                cachedDawn != isDawnPhase || cachedTheme != themeId ||
                cachedReefBaked != flatReefBake || cachedWeather != wxKey) {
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
                cachedDawn = isDawnPhase;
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
    // Theme ambient flourishes in upper/mid water (v29.8: stripe-free 2D checkerboard silk feathering + tilted waterline clipping!).
    if (tankTheme == TankTheme::Aurora) {
        // Silky multi-tier feathered emerald-cyan & lavender aurora curtains clipped strictly below tilted waterline!
        for (int b = 0; b < 3; ++b) {
            const float bx0 = 64.0f + float(b) * 92.0f + fastSin(ambientTime * 0.45f + float(b) * 1.9f) * 18.0f;
            const uint32_t topPack = packRgb565(b == 1 ? rgb(198, 174, 255) : rgb(140, 240, 252));
            const uint32_t midPack = packRgb565(b == 1 ? rgb(172, 202, 254) : rgb(126, 246, 234));
            const uint32_t botPack = packRgb565(b == 1 ? rgb(146, 230, 254) : rgb(114, 252, 214));
            const float peakA = b == 1 ? 2.65f : 3.25f;
            const int yTop = std::max(24, std::min(126, int(waterSurfaceYAt(bx0) + 3.0f)));
            const int yBot = std::min(156, yTop + 106);
            const float spanInv = 1.0f / float(std::max(28, yBot - yTop));
            for (int y = yTop; y < yBot; ++y) {
                const float frac = float(y - yTop) * spanInv;
                const float envTop = frac < 0.24f ? (frac / 0.24f) : 1.0f;
                const float envBot = frac > 0.36f ? (1.0f - (frac - 0.36f) / 0.64f) : 1.0f;
                const float env = envTop * envTop * envBot * envBot;
                const float fA = peakA * env;
                if (fA < 0.22f) continue;
                const int cx = int(bx0 + fastSin(float(y) * 0.036f + ambientTime * 0.68f + float(b) * 1.3f) * 13.5f + slosh * 0.26f * frac);
                if (y < int(waterSurfaceYAt(float(cx))) + 2) continue;
                const int hw = std::max(4, int((21.0f - frac * 8.5f) * (0.86f + 0.14f * fastSin(float(y) * 0.055f + ambientTime * 0.9f + float(b)))));
                const uint32_t aPack = frac < 0.36f ? topPack : (frac < 0.68f ? midPack : botPack);
                const int x0 = std::max(0, cx - hw), x1 = std::min(W - 1, cx + hw);
                if (x0 >= x1) continue;
                const int mid0 = std::max(x0, cx - (hw * 2) / 3), mid1 = std::min(x1, cx + (hw * 2) / 3);
                const int core0 = std::max(mid0, cx - hw / 3), core1 = std::min(mid1, cx + hw / 3);
                uint16_t *row = p + y * W;
                const float fEdge = fA * 0.30f;
                const float fMid  = fA * 0.62f;
                if (x0 < mid0) blendSpanDither2D(row, x0, mid0 - 1, y, aPack, fEdge);
                if (mid1 < x1) blendSpanDither2D(row, mid1 + 1, x1, y, aPack, fEdge);
                if (mid0 < core0) blendSpanDither2D(row, mid0, core0 - 1, y, aPack, fMid);
                if (core1 < mid1) blendSpanDither2D(row, core1 + 1, mid1, y, aPack, fMid);
                if (core0 <= core1) blendSpanDither2D(row, core0, core1, y, aPack, fA);
            }
        }
        // Twinkling icy starlight diamond dust drifting gently across Aurora deep sea (tilted-waterline clipped!).
        for (int s = 0; s < 10; ++s) {
            const int sx = (s * 33 + 14 + int(fastSin(ambientTime * 0.6f + s * 1.9f) * 12.0f + slosh * 0.72f) + W * 2) % W;
            const int sy = 34 + ((s * 29 + int(ambientTime * (4.0f + (s % 3)))) % 156);
            const int minSy = std::max(28, int(waterSurfaceYAt(float(sx))) + 3);
            const unsigned tw = 4u + unsigned((0.5f + 0.5f * fastSin(ambientTime * 3.1f + s * 2.3f)) * 7.0f);
            if (sx >= 1 && sx < W - 1 && sy >= minSy && sy < H - 24) {
                blendPixel(p[sy * W + sx], rgb(228, 252, 255), tw);
                if (tw > 8) {
                    blendPixel(p[sy * W + sx - 1], rgb(168, 236, 255), tw / 2);
                    blendPixel(p[sy * W + sx + 1], rgb(168, 236, 255), tw / 2);
                }
            }
        }
    } else if (tankTheme == TankTheme::Sakura) {
        // Gentle drifting pastel sakura petals + warm rose-pearl underwater shimmer motes (tilted-waterline clipped!).
        const uint16_t petalLight = rgb(255, 224, 236);
        const uint16_t petalMid = rgb(252, 182, 206);
        for (int i = 0; i < 9; ++i) {
            const float cycle = fmodf(ambientTime * (0.045f + (i % 3) * 0.012f) + i * 0.13f, 1.0f);
            const int px = (i * 39 + 18 + int(fastSin(ambientTime * 0.9f + i * 1.4f) * 16.0f + slosh * 0.80f) + W * 2) % W;
            const int py = 28 + int(cycle * 170.0f);
            const int minPy = std::max(28, int(waterSurfaceYAt(float(px))) + 3);
            if (py < minPy || py >= H - 26) continue;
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
            const int minMy = std::max(30, int(waterSurfaceYAt(float(mx))) + 3);
            const unsigned ma = 3u + unsigned((0.5f + 0.5f * fastSin(ambientTime * 2.4f + m)) * 5.0f);
            if (mx >= 1 && mx < W - 1 && my >= minMy && my < H - 28) {
                blendPixel(p[my * W + mx], rgb(255, 242, 236), ma);
            }
        }
    } else if (tankTheme == TankTheme::Amber) {
        // Warm Lo-Fi Sunset Café Reef: seamless 2D-dithered honey-peach upper glow + lazy golden floating bokeh motes!
        const uint32_t ambPack = packRgb565(rgb(255, 198, 128));
        const float baseA = night > 0.45f ? 2.15f : 3.05f;
        const bool amberFlat = fabsf(slosh) < 0.8f && surfaceOpenAmount() < 0.04f;
        for (int y = 24; y < 96; ++y) {
            const float t = clampf(float(y - 24) / 72.0f, 0.0f, 1.0f);
            const float fA = baseA * (1.0f - t) * (1.0f - t * 0.55f);
            if (fA < 0.22f) break;
            if (amberFlat) {
                blendSpanDither2D(p + y * W, 0, W - 1, y, ambPack, fA);
            } else {
                for (int bx = 0; bx < W; bx += 16) {
                    const int bx1 = std::min(W - 1, bx + 15);
                    if (y >= int(waterSurfaceYAt(float(bx + 8))) + 1) {
                        blendSpanDither2D(p + y * W, bx, bx1, y, ambPack, fA);
                    }
                }
            }
        }
        const uint16_t goldDust = rgb(255, 236, 168);
        const uint16_t peachDust = rgb(255, 198, 152);
        for (int m = 0; m < 10; ++m) {
            const float cyc = fmodf(ambientTime * (0.032f + (m % 3) * 0.009f) + m * 0.13f, 1.0f);
            const int mx = (24 + m * 31 + int(fastSin(ambientTime * 0.55f + m * 1.6f) * 12.0f + slosh * 0.6f) + W * 2) % W;
            const int my = 34 + int(cyc * 158.0f);
            const int minMy = std::max(30, int(waterSurfaceYAt(float(mx))) + 3);
            const unsigned ma = 3u + unsigned((0.5f + 0.5f * fastSin(ambientTime * 2.1f + m * 1.9f)) * 6.0f);
            if (mx >= 3 && mx < W - 3 && my >= minMy && my < H - 26) {
                blendEllipse(p, mx, my, (m % 3 == 0) ? 2 : 1, (m % 3 == 0) ? 2 : 1, (m & 1) ? goldDust : peachDust, ma);
            }
        }
    } else if (daylight > 0.35f && !quiet) {
        // Live outdoor Clear/Cloudy/Windy upper-water lighting flourishes (tilted-waterline clipped!).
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
                    for (int bx = 0; bx < W; bx += 16) {
                        if (y >= int(waterSurfaceYAt(float(bx + 8))) + 1) {
                            blendSpanFast(p + y * W, bx, std::min(W - 1, bx + 15), upper ? ov2 : ov1, upper ? 14u : 15u);
                        }
                    }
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
                    if (x0 < x1 && sy >= int(waterSurfaceYAt(float((x0 + x1) >> 1))) + 2) {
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
            const int sy = std::max(28, int(waterSurfaceYAt(float(sx))) + 3) + (s % 3) * 5;
            const unsigned sa = (isClear ? 3u : 2u) + unsigned((0.5f + 0.5f * fastSin(ambientTime * 2.8f + s * 2.1f)) * (isCloudy ? 3.0f : 5.5f));
            if (sx >= 2 && sx < W - 2 && sy < H - 30) {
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
    }
    // Time-shifting underwater sunlit God Rays (silky multi-tier feathered conical beams coupled to tilted waterline refraction!).
    if (daylight > 0.38f && !quiet && wonder.type != WonderType::RainRainbow && liveWeather != WeatherKind::Cloudy) {
        const float sunPhase = clockMin >= 0 ? clampf((float(clockMin) - 360.0f) / 780.0f, 0.0f, 1.0f) : 0.45f;
        const float liquidRefract = slosh * 0.42f + sloshVelocity * 0.08f;
        const float slant = (0.5f - sunPhase) * 64.0f + (fabsf(0.5f - sunPhase) < 0.12f ? 18.0f : 0.0f) + liquidRefract;
        const int pitchWidthBoost = int(clampf(-pitchSlosh * 0.14f, -2.0f, 3.0f));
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
            const int yStart = std::max(24, std::min(96, int(waterSurfaceYAt(float(baseX[r])) + 2.0f) & ~1));
            const float spanInv = 1.0f / float(std::max(32, 186 - yStart));
            for (int y = yStart; y < 186; y += 2) {
                const float frac = float(y - yStart) * spanInv;
                const float envTop = frac < 0.10f ? (frac / 0.10f) : 1.0f;
                const float envBot = (1.0f - frac) * (1.0f - frac * 0.45f);
                float fAlpha = maxIntensity * envTop * envBot;
                const int cx = int(baseX[r] + sway + slant * frac);
                const int hw = std::max(4, 6 + pitchWidthBoost + int(frac * 16.0f));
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
    // Soft horizon shimmer across the upper water during morning dawn or golden sunset (pre-baked into bgCache when flat!).
    if (warm > 0.12f && !flatReefBake) {
        const uint32_t horizonPack = packRgb565(isDawnPhase ? rgb(255, 244, 206) : rgb(255, 206, 174));
        const unsigned ga = static_cast<unsigned>(clampf(warm * (isDawnPhase ? 3.0f : 3.5f), 1.0f, 4.0f));
        for (int y = 0; y < 68; ++y) {
            const unsigned ra = (y > 38) ? std::max(1u, ga * (68 - y) / 30) : ga;
            blendSpanFast(p + y * W, 0, W - 1, horizonPack * ra + 0x01004008u, 16u - ra);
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
    // v30.0 Ultra-soft daytime seabed caustic softening beneath low-gliding fish (pure watercolor light-block, zero dark oval!)
    if (daylight > 0.35f && !quiet) {
        const uint16_t softShadeCol = tankTheme == TankTheme::Sakura ? rgb(186, 174, 198)
                                    : tankTheme == TankTheme::Aurora ? rgb(134, 184, 210)
                                    : tankTheme == TankTheme::Amber  ? rgb(174, 178, 162) : rgb(148, 194, 206);
        for (int fi = 0; fi < activeFishCount; ++fi) {
            const auto &f = fish[fi];
            if (f.activity != FishActivity::Swim || f.hiding || f.y <= 162.0f) continue;
            const float lowAmt = clampf((f.y - 162.0f) / 34.0f, 0.0f, 1.0f) * daylight;
            if (lowAmt < 0.08f) continue;
            const int sx = int(f.x + f.edgeOffset) + int((0.5f - f.z) * parallaxX * 14.0f);
            const int sy = int(clampf(210.0f + f.z * 16.0f, 208.0f, 228.0f));
            const float sc = fishDepthScale(f.z);
            const int rx = std::max(8, int(14.0f * sc + (1.0f - lowAmt) * 6.0f));
            const int ry = std::max(3, int(4.5f * sc + (1.0f - lowAmt) * 2.0f));
            drawRadialWatercolorGlow(p, sx, sy, rx, ry, softShadeCol, lowAmt * 2.5f);
        }
    }
    // Soft translucent water-surface glints preserve the crayon paper texture (strictly below live tilted waterline!).
    const uint32_t glintPack7 = packRgb565(sceneColor(225, 252, 245)) * 7u + 0x01004008u;
    const uint32_t glintPack5 = packRgb565(sceneColor(225, 252, 245)) * 5u + 0x01004008u;
    for (int ray = 0; ray < 5; ++ray) {
        const int x = 18 + ray * 68 + int(fastSin(ambientTime * .35f + ray) * 3.0f + slosh * .08f);
        const int len = 10 + ray % 3 * 4;
        const int surfY = int(waterSurfaceYAt(float(x + len / 2)) + 0.5f);
        const int y = std::max(surfY + 6, 36 + ray % 3 * 19 + int(fastSin(ambientTime * .42f + ray * 1.7f) * 2.0f));
        const int x0 = std::max(0, x), x1 = std::min(W - 1, x + len - 1);
        if (y >= 0 && y < H - 30 && x0 <= x1) blendSpanFast(p + y * W, x0, x1, glintPack7, 9u);
        const int b0 = std::max(0, x + 2), b1 = std::min(W - 1, x + len - 3);
        if (y + 1 >= 0 && y + 1 < H - 30 && b0 <= b1) blendSpanFast(p + (y + 1) * W, b0, b1, glintPack5, 11u);
    }
    // Dreamy bioluminescent sea-fireflies + real-date nighttime Starry Sky & Tilt-Refracted Watercolor Lunar Reflection!
    if (night > 0.12f) {
        if (night > 0.18f) {
            const float starVis = clampf((night - 0.18f) * 1.45f, 0.0f, 1.0f);
            // Soft twinkling starry reflection through upper surface glass (serene sky-anchored, gentle wave shimmer).
            for (int s = 0; s < 14; ++s) {
                const int sx = (16 + s * 22 + int(fastSin(ambientTime * 0.55f + s * 1.7f) * 2.2f + slosh * 0.06f) + W) % W;
                const int sy = 15 + ((s * 17) % 58);
                if (sy < int(waterSurfaceYAt(float(sx)) + 2.0f)) continue;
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
            // Real-Date Lunar Phase underwater reflection (v29.6/v29.7: watercolor halo + tilt depth + tap ripples!).
            const bool superMoon = (currentHoliday() == HolidayKind::MidAutumn);
            const float phase = superMoon ? 0.50f : currentLunarPhase(); // 0=new, 0.5=full
            const int mr = superMoon ? 13 : 10;
            int mcx = 258, mcy = 48;
            moonCenter(mcx, mcy);
            const int surfMid  = int(waterSurfaceYAt(float(mcx)) + 0.5f);
            const int surfEdge = std::max(int(waterSurfaceYAt(float(std::max(0, mcx - mr))) + 0.5f),
                                          int(waterSurfaceYAt(float(std::min(W - 1, mcx + mr))) + 0.5f));
            const int surfAtMoon = std::max(surfMid, surfEdge);
            const float illum = 0.5f * (1.0f - cosf(phase * 6.2831853f)); // 0..1 brightness fraction
            const uint16_t moonCol = superMoon ? rgb(255, 228, 140) : rgb(246, 242, 214);
            const uint16_t haloCol = superMoon ? rgb(255, 206, 114) : rgb(186, 218, 248);
            // Continuous quartic radial watercolor moon aura with 2x2 micro-dither & per-X tilted waterline clip!
            static constexpr float bayer2[4] = {0.125f, 0.625f, 0.875f, 0.375f};
            const int haloR = mr + (superMoon ? 17 : 14);
            const int haloR2 = haloR * haloR;
            const float invHaloR2 = 1.0f / float(haloR2);
            const float haloPeak = clampf(starVis * (3.6f + illum * (superMoon ? 5.6f : 3.8f)), 1.6f, 9.0f);
            const int hX0 = std::max(0, mcx - haloR);
            const int hX1 = std::min(W - 1, mcx + haloR);
            int16_t haloMinY[64]{};
            for (int px = hX0; px <= hX1 && (px - hX0) < 64; ++px) {
                haloMinY[px - hX0] = int16_t(std::max(12, int(waterSurfaceYAt(float(px)) + 2.5f)));
            }
            for (int dy = -haloR; dy <= haloR; ++dy) {
                const int py = mcy + dy;
                if (py < 12 || py >= H - 22) continue;
                const int rem2 = haloR2 - dy * dy;
                if (rem2 <= 0) continue;
                const int hw = int(sqrtf(float(rem2)));
                const int x0 = std::max(hX0, mcx - hw);
                const int x1 = std::min(hX1, mcx + hw);
                uint16_t *row = p + py * W;
                const int bRow = (py & 1) << 1;
                const int dy2 = dy * dy;
                for (int px = x0; px <= x1; ++px) {
                    if (py < int(haloMinY[px - hX0])) continue;
                    const int dx = px - mcx;
                    const float t2 = float(dx * dx + dy2) * invHaloR2;
                    if (t2 >= 1.0f) continue;
                    const float inv = 1.0f - t2;
                    const float fA = haloPeak * inv * inv;
                    const unsigned ha = static_cast<unsigned>(fA + bayer2[bRow | (px & 1)]);
                    if (ha > 0u) blendPixel(row[px], haloCol, ha);
                }
            }
            const float cosP = cosf(phase * 6.2831853f); // +1 new, 0 quarter, -1 full
            const bool waxing = phase <= 0.5f;
            const float fLitA = clampf(starVis * (superMoon ? 12.5f : 10.2f), 2.0f, 12.5f);
            const float fDimA = clampf(starVis * 2.2f, 1.0f, 3.0f);
            const float fMr = float(mr);
            // v31.1 Plan A ("静水圆月，浪起碎银"): calm water -> crystal-clear tranquil round moon (ZERO jelly wobble!);
            // wavy/sloshing/tapped water -> shatters IN PLACE into glistening horizontal silver wave slivers, then coalesces!
            const float sloshDisturb = clampf(fabsf(sloshVelocity) * 0.011f + fabsf(slosh) * 0.0045f + fabsf(pitchSloshVelocity) * 0.014f, 0.0f, 1.0f);
            const float tapDisturb = (time < moonRippleUntil) ? clampf((moonRippleUntil - time) / 2.4f, 0.0f, 1.0f) * 0.85f
                                   : (rippleTime > 0.02f ? clampf(rippleTime * 1.4f, 0.0f, 0.70f) : 0.0f);
            const float stirDisturb = clampf(stirEnergy * 0.85f, 0.0f, 0.85f);
            const float waveEnergy = clampf(std::max(sloshDisturb, std::max(tapDisturb, stirDisturb)), 0.0f, 1.0f);
            for (int dy = -mr; dy <= mr; ++dy) {
                const int py = mcy + dy;
                if (py < 12 || py >= H - 20) continue;
                const float baseHalfW = sqrtf(float(std::max(0, mr * mr - dy * dy)));
                const float sliceWave = 0.5f + 0.5f * fastCos(float(py) * 1.18f - ambientTime * 4.4f);
                const float rowStretch = 1.0f + waveEnergy * (0.16f + 0.62f * sliceWave);
                const float rowFade = (1.0f - waveEnergy * 0.24f) * (1.0f - waveEnergy * 0.72f * (1.0f - sliceWave));
                const float halfW = baseHalfW * rowStretch;
                const float termX = halfW * cosP;
                const int microShimmerDx = (waveEnergy > 0.03f)
                    ? int(fastSin(float(py) * 0.85f - ambientTime * 4.8f) * (waveEnergy * 2.2f))
                    : 0;
                const int iHW = int(halfW + 0.4f);
                const float invStretch = 1.0f / rowStretch;
                for (int dx = -iHW; dx <= iHW; ++dx) {
                    const int px = mcx + dx + microShimmerDx;
                    if (px < 0 || px >= W) continue;
                    const int localSurfY = (px >= hX0 && px <= hX1 && (px - hX0) < 64)
                        ? int(haloMinY[px - hX0]) : std::max(12, int(waterSurfaceYAt(float(px)) + 2.5f));
                    if (py < localSurfY) continue;
                    const float normDx = float(dx) * invStretch;
                    const float dist = sqrtf(normDx * normDx + float(dy * dy));
                    const float surfSoft = (py < localSurfY + 3) ? (0.35f + 0.22f * float(py - localSurfY)) : 1.0f;
                    const float edgeF = clampf((fMr + 0.45f - dist) * 0.62f, 0.0f, 1.0f) * surfSoft * rowFade;
                    if (edgeF <= 0.04f) continue;
                    const bool lit = waxing ? (float(dx) >= termX) : (float(dx) <= -termX);
                    const unsigned pa = static_cast<unsigned>((lit ? fLitA : fDimA) * edgeF + 0.5f);
                    if (pa > 0u) blendPixel(p[py * W + px], lit ? moonCol : haloCol, pa);
                }
            }
            // Serene shimmering moonlight veil & anchored silver water-sheen (calm -> hushed; wavy -> sparkling "碎银"!)
            const bool fullMoonNight = superMoon || isFullMoonPhase(phase);
            const float beamSlant = -10.0f + slosh * 0.045f; // Calm natural Snell water refraction!
            const int surfAtMoonSpan = std::max(surfAtMoon, std::max(
                int(waterSurfaceYAt(float(std::max(0, mcx - 24))) + 0.5f),
                int(waterSurfaceYAt(float(std::min(W - 1, mcx + 24))) + 0.5f)));
            if (fullMoonNight) {
                // v29.8/v31.1 Stripe-Free 2D-Dithered 3-Tier Silver-Pearl Moonbeam Veil (strictly below live tilted waterline!)
                const uint16_t beamCol = superMoon ? rgb(255, 224, 152) : rgb(206, 232, 255);
                const uint32_t beamPack = packRgb565(beamCol);
                const float pulse = 0.85f + 0.15f * fastSin(ambientTime * 0.80f);
                const int yBeamStart = std::max(mcy + mr + 2, surfAtMoonSpan + 4);
                const int yBeamEnd = std::min(H - 18, 218);
                const float spanInv = 1.0f / float(std::max(32, yBeamEnd - yBeamStart));
                const float pitchWiden = clampf(-pitchSlosh * 0.10f, -1.2f, 3.0f) + waveEnergy * 2.0f;
                for (int sy = yBeamStart; sy < yBeamEnd; ++sy) {
                    const float frac = float(sy - yBeamStart) * spanInv;
                    const float envTop = frac < 0.08f ? (frac / 0.08f) : 1.0f;
                    const float envBot = (1.0f - frac) * (1.0f - frac * 0.55f);
                    const float env = envTop * envBot * starVis * pulse;
                    const float fCore = env * (superMoon ? 3.1f : 2.45f);
                    if (fCore < 0.22f) continue;
                    const int outerHalf = std::max(4, int(float(mr) * (1.20f + frac * 1.65f) + pitchWiden));
                    const int midHalf   = std::max(3, int(float(mr) * (0.74f + frac * 1.08f) + pitchWiden * 0.6f));
                    const int coreHalf  = std::max(2, int(float(mr) * (0.36f + frac * 0.55f)));
                    const int cxBeam = mcx + int(frac * beamSlant) + int(fastSin(ambientTime * 0.90f + frac * 2.4f) * (0.8f + waveEnergy * 1.6f));
                    const int ox0 = std::max(6, cxBeam - outerHalf), ox1 = std::min(W - 7, cxBeam + outerHalf);
                    const int mx0 = std::max(ox0, cxBeam - midHalf),  mx1 = std::min(ox1, cxBeam + midHalf);
                    const int ix0 = std::max(mx0, cxBeam - coreHalf), ix1 = std::min(mx1, cxBeam + coreHalf);
                    uint16_t *row = p + sy * W;
                    const float fOut = fCore * 0.30f;
                    const float fMid = fCore * 0.60f;
                    if (ox0 < mx0) blendSpanDither2D(row, ox0, mx0 - 1, sy, beamPack, fOut);
                    if (mx1 < ox1) blendSpanDither2D(row, mx1 + 1, ox1, sy, beamPack, fOut);
                    if (mx0 < ix0) blendSpanDither2D(row, mx0, ix0 - 1, sy, beamPack, fMid);
                    if (ix1 < mx1) blendSpanDither2D(row, ix1 + 1, mx1, sy, beamPack, fMid);
                    if (ix0 <= ix1) blendSpanDither2D(row, ix0, ix1, sy, beamPack, fCore);
                }
            }
            // Anchored directly beneath the moon (NEVER dragged 40px downward on tilt; clips cleanly per-band below live waterline!)
            const float ripStretch = 0.86f + waveEnergy * 0.72f + surfaceOpenAmount() * 0.24f;
            const int bands = (waveEnergy > 0.20f) ? (superMoon ? 7 : 6) : (superMoon ? 5 : 4);
            const int ripBaseY = mcy + mr + 5;
            for (int b = 0; b < bands; ++b) {
                const int by = ripBaseY + int(float(b) * (5.8f + surfaceOpenAmount() * 1.2f));
                if (by >= H - 30) break;
                const float bwF = (float(mr) * (1.02f - b * 0.14f)) * (0.45f + 0.55f * illum) * ripStretch;
                const int bw = std::max(3, int(bwF));
                const float swayAmp = 0.75f + waveEnergy * (3.2f + float(b) * 0.55f);
                const int bx = mcx + int(fastSin(ambientTime * (1.35f + waveEnergy * 2.4f) + float(b) * 1.45f) * swayAmp);
                const int surfNeed = std::max(int(waterSurfaceYAt(float(std::max(0, bx - bw - 2))) + 2.5f),
                                              int(waterSurfaceYAt(float(std::min(W - 1, bx + bw + 2))) + 2.5f));
                if (by < surfNeed) continue;
                const float waveBright = 0.82f + waveEnergy * 0.42f * (0.5f + 0.5f * fastCos(ambientTime * 5.2f + float(b) * 1.9f));
                const unsigned ba = static_cast<unsigned>(clampf(starVis * (0.35f + 0.65f * illum) * waveBright * (superMoon ? 6.8f : fullMoonNight ? 5.6f : 4.6f) * (1.0f - b * 0.13f), 1.0f, 8.5f));
                blendEllipse(p, bx, by, bw + 2, 2, haloCol, std::max(1u, ba / 2u));
                blendEllipse(p, bx, by, bw, 1, moonCol, ba);
            }
            // v29.7 Interactive Moon-Tap Concentric Shimmering Silver Ripples (strictly clipped below tilted waterline!)
            if (time < moonRippleUntil) {
                const float rem = clampf((moonRippleUntil - time) / 2.4f, 0.0f, 1.0f);
                const float prog = 1.0f - rem;
                const uint16_t ringCol = superMoon ? rgb(255, 236, 172) : rgb(224, 246, 255);
                for (int ring = 0; ring < 2; ++ring) {
                    const float rp = clampf(prog * 1.25f - float(ring) * 0.26f, 0.0f, 1.0f);
                    if (rp <= 0.02f || rp >= 0.99f) continue;
                    const float rx = float(mr + 2) + rp * 26.0f;
                    const float ry = float(mr + 2) * 0.82f + rp * 19.0f;
                    const unsigned ra = static_cast<unsigned>(clampf((1.0f - rp) * 10.5f, 1.0f, 10.0f));
                    for (int seg = 0; seg < 24; ++seg) {
                        const float ang = float(seg) * (6.2831853f / 24.0f) + rp * 0.35f;
                        const int px = mcx + int(fastCos(ang) * rx);
                        const int py = mcy + int(fastSin(ang) * ry);
                        if (px >= 1 && px < W - 1 && py >= int(waterSurfaceYAt(float(px))) + 2 && py < H - 22) {
                            blendPixel(p[py * W + px], ringCol, ra);
                        }
                    }
                }
            }
        }
        for (int m = 0; m < 12; ++m) {
            const float pulse = 0.45f + 0.55f * sinf(ambientTime * (1.1f + (m % 4) * .25f) + m * 2.1f);
            const unsigned alpha = static_cast<unsigned>(clampf(night * pulse * 12.0f, 0.0f, 12.0f));
            if (alpha < 2) continue;
            const int mx = (24 + m * 27 + int(sinf(ambientTime * .45f + m * 1.3f) * 14.0f) + W) % W;
            const int my = 48 + ((m * 37 + 180 - int(fmodf(ambientTime * (3.5f + m % 3), 145.0f))) % 145);
            if (my < std::max(34, int(waterSurfaceYAt(float(mx))) + 5)) continue;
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
    const int bgPy = int(parallaxY * 4.2f);
    const int midBackPx = int(parallaxX * 3.2f);
    const int midBackPy = int(parallaxY * 2.2f);
    const int fgGrassPx = int(parallaxX * -5.8f);
    const int fgGrassPy = int(parallaxY * -3.6f);
    const int fgSandPx = int(parallaxX * -7.8f);
    const int fgSandPy = int(parallaxY * -5.0f);
    const int ultraFgPx = int(parallaxX * -13.0f);
    const int ultraFgPy = int(parallaxY * -8.5f);
    // v33.0 Continuous depth-interpolated sand-plane parallax + grounded 3D sand contact shadow / nestled sand lip!
    const auto sandPxAt = [&](float gY) -> int {
        const float t = clampf((gY - 204.0f) / 30.0f, 0.0f, 1.0f);
        return int(float(midBackPx) + (float(fgSandPx) - float(midBackPx)) * t);
    };
    const auto sandPyAt = [&](float gY) -> int {
        const float t = clampf((gY - 204.0f) / 30.0f, 0.0f, 1.0f);
        return int(float(midBackPy) + (float(fgSandPy) - float(midBackPy)) * t);
    };
    const auto drawSandContact = [&](int cx, int groundY, int rx, float liftPx) {
        const float liftF = clampf(liftPx / 46.0f, 0.0f, 1.0f);
        if (liftF > 0.90f) return;
        const int gy = std::max(194, std::min(H - 2, groundY));
        const int shRx = std::max(4, int(float(rx) * (1.0f - liftF * 0.42f)));
        const int shRy = std::max(2, int(3.0f - liftF * 1.4f));
        const unsigned aOut = static_cast<unsigned>(clampf((1.0f - liftF) * (night > 0.45f ? 5.0f : 6.0f), 1.0f, 6.0f));
        const unsigned aIn  = static_cast<unsigned>(clampf((1.0f - liftF) * (night > 0.45f ? 7.0f : 8.5f), 1.0f, 9.0f));
        const uint16_t shCol = applyTint(night > 0.45f ? rgb(22, 38, 68) : rgb(142, 114, 78), pRed, pGreen, pBlue);
        blendEllipse(p, cx, gy, shRx, shRy, shCol, aOut);
        blendEllipse(p, cx, gy, std::max(3, shRx * 2 / 3), std::max(1, shRy - 1), shCol, aIn);
    };
    const auto drawSandLipOver = [&](int cx, int groundY, int rx, float liftPx) {
        if (liftPx > 3.5f) return;
        const int gy = std::max(196, std::min(H - 2, groundY));
        const uint16_t lipCol = applyTint(night > 0.45f ? rgb(82, 102, 134) : rgb(244, 224, 178), pRed, pGreen, pBlue);
        blendEllipse(p, cx, gy + 1, std::max(4, rx), 2, lipCol, 6u);
    };
    const float sunPhase3D = clockMin >= 0 ? clampf((float(clockMin) - 360.0f) / 780.0f, 0.0f, 1.0f) : 0.45f;
    const float sunSlant3D = (0.5f - sunPhase3D) * 56.0f + slosh * 0.42f + sloshVelocity * 0.08f;
    const float lightDirX3D = night > 0.50f
        ? clampf(0.46f + slosh * 0.008f, -0.72f, 0.72f)
        : clampf((sunPhase3D - 0.45f) * 1.15f - slosh * 0.010f, -0.72f, 0.72f);
    const uint16_t fogCol3D = tankTheme == TankTheme::Sakura
        ? sceneColor(178, 178, 212)
        : tankTheme == TankTheme::Aurora ? sceneColor(94, 152, 186)
        : tankTheme == TankTheme::Amber  ? sceneColor(154, 152, 134)
        : sceneColor(122, 184, 206);
    const uint16_t rimCol3D = night > 0.45f ? rgb(194, 238, 255)
        : warm > 0.25f ? rgb(255, 232, 182)
        : tankTheme == TankTheme::Sakura ? rgb(255, 238, 246)
        : tankTheme == TankTheme::Amber  ? rgb(255, 236, 188)
        : rgb(238, 255, 246);
    const uint16_t shadeCol3D = night > 0.45f ? rgb(24, 42, 78)
        : tankTheme == TankTheme::Sakura ? rgb(114, 92, 132)
        : tankTheme == TankTheme::Amber  ? rgb(76, 68, 62)
        : rgb(38, 82, 114);
    const uint16_t sssCol3D = night > 0.45f ? rgb(176, 228, 255)
        : tankTheme == TankTheme::Sakura ? rgb(255, 224, 238)
        : tankTheme == TankTheme::Aurora ? rgb(198, 248, 255)
        : rgb(255, 242, 198);
    const uint16_t inkRimCol3D = night > 0.45f ? rgb(108, 152, 196)
        : tankTheme == TankTheme::Sakura ? rgb(178, 150, 182)
        : tankTheme == TankTheme::Amber  ? rgb(188, 154, 118)
        : rgb(142, 178, 190);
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
            const float dx = float(fx) - (clamX + float(fgSandPx));
            const float dy = float(fy) - (clamY - 18.0f + float(fgSandPy));
            if (dy <= 16.0f) {
                const float d2 = dx * dx + dy * dy;
                if (d2 < 76.0f * 76.0f) {
                    best = clampf((1.0f - d2 * (1.0f / (76.0f * 76.0f))) * clamGlowStrength, 0.0f, 1.0f);
                }
            }
        }
        if (isColdWeatherActive()) {
            const float dx = float(fx) - float(caveX - 10 + midBackPx);
            const float dy = float(fy) - float(caveY - 4 + midBackPy);
            const float d2 = dx * dx + dy * dy;
            if (d2 < 56.0f * 56.0f) {
                const float g = clampf((1.0f - d2 * (1.0f / (56.0f * 56.0f))) * 0.88f, 0.0f, 0.88f);
                if (g > best) { best = g; outCol = rgb(255, 202, 118); }
            }
        }
        if (lantern.active) {
            const float dx = float(fx) - (lanternBulbX + float(midBackPx));
            const float dy = float(fy) - (lanternBulbY + float(midBackPy));
            const float d2 = dx * dx + dy * dy;
            if (d2 < 92.0f * 92.0f) {
                const float g = clampf((1.0f - d2 * (1.0f / (92.0f * 92.0f))) * 1.15f, 0.0f, 1.0f);
                if (g > best) { best = g; outCol = lanternLightCol; }
            }
        }
        if (time < chestOpenUntil) {
            const float dx = float(fx) - (chestX + float(fgSandPx));
            const float dy = float(fy) - (chestY - 12.0f + float(fgSandPy));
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
                    const int zy = caveY + midBackPy - 30 - int(cycle * 16.0f);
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
                const int py = int(f.y) + fgGrassPy - 6 + int(sinf(time * 2.9f + f.phase) * 1.5f);
                const bool blinking = fmodf(time + f.phase * .17f, 4.1f) > 3.88f;
                const auto *fc = getFastFish(f.species);
                drawFish(p, f.species, px, py, patch.exitDirection, 0.92f, f.phase,
                         blinking, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                         fRed, fGreen, fBlue, fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0);
                continue;
            }
            const int fPx = (f.activity == FishActivity::Swim) ? int((0.5f - f.z) * parallaxX * 18.5f) : midBackPx;
            const int fPy = (f.activity == FishActivity::Swim) ? int((0.5f - f.z) * parallaxY * 13.0f) : midBackPy;
            const int x = int(f.x + f.edgeOffset) + fPx;
            const int y = int(f.y) + fPy;
            const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
            const bool isGlassPeek = (f.activity == FishActivity::Swim && time < f.glassPeekUntil);
            const float dScale = (f.activity == FishActivity::Swim) ? (fishDepthScale(f.z) + (isGlassPeek ? 0.07f : 0.0f)) : 1.0f;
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
                                     f.quirk == FishQuirk::BellyFloat || f.quirk == FishQuirk::HorizontalTwirl ||
                                     f.quirk == FishQuirk::FigureEight || f.quirk == FishQuirk::DolphinArc ||
                                     f.quirk == FishQuirk::TailSplash || f.quirk == FishQuirk::AnemoneSnuggle);
            if (f.quirk == FishQuirk::YawnStretch) {
                eyeExpr = EyeExpr::Sleepy;
            } else if (f.scareUntil > time || (isPuffer(f.species) && f.puff > 0.18f) ||
                       (showMood && (f.mood == FishMood::Surprised || f.mood == FishMood::Dizzy))) {
                eyeExpr = EyeExpr::Surprised;
            } else if (f.quirk == FishQuirk::ChaseOwnBubble || laserActive()) {
                eyeExpr = EyeExpr::Starry;
            } else if (happyBliss || chewRem > 0.0f || reactionRem > 0.35f || fedRem > 0.0f ||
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
            const bool rosyBlush = happyBliss || chewRem > 0.0f || time < f.fullUntil || time < f.socialUntil;
            const float stretchAmt = (f.quirk == FishQuirk::YawnStretch)
                ? sinf(clampf((0.95f - (f.quirkUntil - time)) / 0.95f, 0.0f, 1.0f) * 3.1415926f)
                : 0.0f;
            uint16_t localGlowCol = clamLightCol;
            const float localGlow = (f.activity == FishActivity::Swim) ? computeLocalUnderGlow(x, y, localGlowCol) : 0.0f;
            const float sandBounce = (f.activity == FishActivity::Swim && y > 132)
                ? clampf((float(y) - 132.0f) / 62.0f, 0.0f, 1.0f) * (night > 0.45f ? 0.30f : 0.62f)
                : 0.0f;
            const uint16_t sandBounceCol = night > 0.45f ? rgb(118, 178, 212)
                                         : tankTheme == TankTheme::Sakura ? rgb(255, 224, 216)
                                         : tankTheme == TankTheme::Aurora ? rgb(186, 236, 248) : rgb(255, 240, 188);
            const FishLighting fishLit{
                true,
                f.activity == FishActivity::Swim ? f.z : 0.52f,
                f.activity == FishActivity::Swim ? computeFishRayLit(x, y) : 0.0f,
                night,
                ambientTime * 2.4f + f.x * 0.05f,
                fogCol3D, rimCol3D, shadeCol3D,
                localGlow,
                localGlowCol,
                sandBounce,
                sandBounceCol,
                lightDirX3D,
                sssCol3D,
                inkRimCol3D
            };
            const float fishPerspTilt = (f.activity == FishActivity::Swim)
                ? clampf(f.zVel * 0.45f + (1.0f - fabsf(f.facing)) * float(f.turnSide) * 0.24f + (isGlassPeek ? 0.18f : 0.0f), -0.30f, 0.30f)
                : 0.0f;
            int hat3DX = -1, hat3DY = -1;
            drawFish(p, f.species, x, y, f.vx >= 0 ? 1 : -1, size, f.phase,
                     blinking, f.puff,
                     reactionRem, f.scareUntil - time, f.vy, hop,
                     fRed, fGreen, fBlue,
                     fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0, f.quirk, showMood,
                     f.facing, eyeExpr, gazeX, gazeY, chewRem, time < f.fullUntil,
                     f.swimEffort, f.smoothPitch, f.turnWhip, f.eatOpen, f.chompPulse,
                     f.finDrag, f.cStartTimer, f.breathePhase, f.napPose, sipRem, isGlassPeek,
                     f.rollAngle + (fabsf(f.bankRoll) > 0.07f ? f.bankRoll * 0.30f : 0.0f), giggleRem, camoAmt, rosyBlush, stretchAmt, &fishLit,
                     fishPerspTilt, f.turnSide, f.yaw3D, &hat3DX, &hat3DY);
            // v11.0/v26.0/v31.1 Subtle Sunbeam Dorsal Water-Caustic Shimmer (3D inflated puffer self-shades!)
            if (!(isPuffer(f.species) && f.puff > 0.22f) && night < 0.45f && f.activity == FishActivity::Swim && f.y < 176.0f && fabsf(f.rollAngle) < 0.35f) {
                const float beamShift = (f.y - 24.0f) * 0.28f + slosh * 0.45f;
                const float dBeam0 = fabsf(f.x - (74.0f + beamShift));
                const float dBeam1 = fabsf(f.x - (168.0f + beamShift));
                const float minD = dBeam0 < dBeam1 ? dBeam0 : dBeam1;
                const float sunF = minD < 28.0f ? (1.0f - minD / 28.0f) : 0.0f;
                const float nearF = f.z > 0.65f ? clampf((f.z - 0.65f) / 0.35f, 0.0f, 1.0f) : 0.0f;
                const float glowF = std::max(sunF, nearF * 0.62f) * (1.0f - night / 0.45f);
                if (glowF > 0.08f) {
                    const unsigned ga = std::max(1u, static_cast<unsigned>(glowF * 5.2f));
                    const uint16_t sunCol = tankTheme == TankTheme::Aurora ? rgb(210, 252, 255)
                                          : tankTheme == TankTheme::Sakura ? rgb(255, 240, 244) : rgb(255, 248, 206);
                    const int dorsalY = y - std::max(4, int(7.0f * size));
                    const int driftX = int(fastSin(ambientTime * 3.1f + f.x * 0.08f) * 3.0f);
                    blendEllipse(p, x + driftX, dorsalY, std::max(5, int(8.5f * size)), 2, sunCol, ga);
                    if (nearF > 0.25f) {
                        blendEllipse(p, x - driftX, dorsalY + 2, std::max(3, int(5.0f * size)), 1, rgb(255, 254, 232), std::max(1u, ga / 2u));
                    }
                }
            }
            if (f.activity == FishActivity::Swim && f.quirk == FishQuirk::ChaseOwnBubble) {
                drawBubble(p, int(f.quirkAnchorX) + fPx, int(f.quirkAnchorY) + fPy, 4, night);
            }
            const int hScaled = int(fish_sprites::sprites[f.species].displayHeight * size *
                                    (isPuffer(f.species) ? (1.0f + 0.94f * clampf(f.puff, 0.0f, 1.55f)) : 1.0f));
            bool wearingHat = false;
            int hatTopY = y - hScaled / 2;
            // Fade/hide 3-star hats cleanly whenever a fish is hidden or turns invisible/camouflaged while sleeping!
            const unsigned hatAlpha16 = (f.hiding || camoAmt >= 0.80f)
                ? 0u
                : (camoAmt > 0.02f ? static_cast<unsigned>(clampf((1.0f - camoAmt * 1.25f) * 16.0f, 0.0f, 16.0f)) : 16u);
            if (hatAlpha16 > 0u && f.activity == FishActivity::Swim && affectionStars(f.species) >= 3 && size > 0.72f && fabsf(f.rollAngle) < 0.90f) {
                const uint8_t hatStyle = speciesHat(f.species);
                const float effFace = fabsf(f.facing) > 0.001f ? f.facing : (f.vx >= 0 ? 1.0f : -1.0f);
                const bool hatFlipLeft = effFace < 0.0f;
                int hatX = x, hatY = y;
                if (hat3DX >= 0 && hat3DY >= 0) {
                    hatX = hat3DX;
                    hatY = hat3DY;
                } else {
                    computeFishHatAnchor(f.species, x, y, size, f.phase, f.puff, effFace, f.smoothPitch, hop, hatX, hatY);
                    if (fabsf(f.rollAngle) > 0.025f) {
                        const float cr = cosf(f.rollAngle), sr = sinf(f.rollAngle);
                        const float lx = float(hatX - x), ly = float(hatY - y);
                        hatX = x + int(lx * cr - ly * sr);
                        hatY = y + int(lx * sr + ly * cr);
                    }
                }
                const bool isXmasNow = currentHoliday() == HolidayKind::Christmas;
                const unsigned hatFogA16 = static_cast<unsigned>(clampf((0.68f - f.z) * 14.5f, 0.0f, 9.0f));
                drawFishHat(p, hatX, hatY, hatStyle, isXmasNow, hatFlipLeft, hatAlpha16,
                            fRed, fGreen, fBlue, fogCol3D, hatFogA16);
                if (hatStyle != 4 && hatAlpha16 >= 6u) {
                    wearingHat = true;
                    hatTopY = hatY - ((hatStyle == 5 || (hatStyle == 0 && isXmasNow)) ? 8 : 5);
                }
                if (hatStyle != 4 && hatAlpha16 >= 12u && time < f.crownGlintUntil) {
                    const float gPhase = sinf((f.crownGlintUntil - time) * 14.0f);
                    if (gPhase > -0.2f) {
                        const int gx = hatX + (hatFlipLeft ? -4 : 4), gy = std::max(6, hatY - 4);
                        const uint16_t gw = tintHatPixel(rgb(255, 255, 232), fRed, fGreen, fBlue, fogCol3D, hatFogA16);
                        const uint16_t gg = tintHatPixel(rgb(255, 224, 96), fRed, fGreen, fBlue, fogCol3D, hatFogA16);
                        if (gx >= 0 && gx < W && gy >= 0 && gy < H) p[gy * W + gx] = gw;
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
                const int baseMy = y - hScaled / 2 - (f.mood == FishMood::Dizzy ? 7 : 10);
                const int my = wearingHat ? std::max(10, std::min(baseMy, hatTopY - 8)) : baseMy;
                drawFishMood(p, mx, my, f.mood, time + i * 0.7f, night);
            } else if (f.activity == FishActivity::Swim && (quiet || isLateNightAwake()) &&
                       f.napPose > 0.68f && reactionRem <= 0.0f && f.scareUntil <= time && !vortexActive() &&
                       fmodf(time * 0.45f + i * 0.41f, 1.8f) < 1.0f) {
                const float cyc = fmodf(time * 0.45f + i * 0.41f, 1.8f);
                const int zx = x + (f.vx >= 0 ? 7 : -7) + int(sinf(cyc * 6.283f) * 2.5f);
                const int zBase = wearingHat ? std::min(y - hScaled / 2 - 6, hatTopY - 5) : (y - hScaled / 2 - 6);
                const int zy = std::max(14, zBase - int(cyc * 12.0f));
                const unsigned za = static_cast<unsigned>(clampf((1.0f - cyc) * 18.0f, 2.0f, 14.0f));
                drawSleepZ(p, zx, zy, cyc > 0.45f, za, night);
            } else if (f.activity == FishActivity::Swim && f.hunger > 0.72f && reactionRem <= 0.0f &&
                       f.scareUntil <= time && fmodf(time + i * 2.3f, 8.5f) < 2.1f) {
                const int hy = wearingHat ? std::max(12, std::min(y - 19, hatTopY - 7)) : std::max(14, y - 19);
                drawHungryBubble(p, x + (f.vx >= 0 ? 8 : -8), hy, night);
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

    // Glossy round hand-drawn bubbles rising lazily through the tank (strictly below live tilted waterline!).
    for (int i = 0; i < 14; ++i) {
        const int x = (i * 73 + 21 + bgPx + int(sinf(ambientTime * 1.1f + i * 1.4f) * 3.5f + slosh * 0.45f) + W * 2) % (W - 12) + 6;
        const int y = 204 + bgPy - int(fmodf(ambientTime * (6.5f + (i % 4) * 1.4f) + i * 31, 186));
        const int radius = (i % 5 == 0) ? 4 : (i % 2 == 0) ? 3 : 2;
        const int minSurfY = std::max(22, int(waterSurfaceYAt(float(x))) + radius + 1);
        if (y < minSurfY || y > 212) continue;
        drawBubble(p, x, y, radius, night);
    }
    // v30.0 Holographic 3-Layer Parallax Underwater Marine Snow (Back z=0.16 -> Mid z=0.52 -> Foreground Bokeh z=0.96!)
    const uint16_t moteCol3D = night > 0.5f ? rgb(176, 224, 248)
                             : tankTheme == TankTheme::Sakura ? rgb(255, 240, 246)
                             : tankTheme == TankTheme::Amber  ? rgb(255, 244, 212)
                             : rgb(236, 254, 250);
    const auto drawMarineSnowLayer = [&](int layer) {
        const int totalMotes = batteryEcoActive ? 6 : 14;
        for (int m = 0; m < totalMotes; ++m) {
            const int mLayer = (m % 3);
            if (mLayer != layer) continue;
            const float mz = (layer == 0) ? 0.16f : ((layer == 1) ? 0.52f : 0.96f);
            const int mPx = int((0.5f - mz) * parallaxX * (layer == 2 ? 24.0f : 18.0f));
            const int mPy = int((0.5f - mz) * parallaxY * (layer == 2 ? 16.0f : 11.5f));
            const int mx = (17 + m * 29 + mPx + int(fastSin(ambientTime * (0.28f + (m % 4) * 0.07f) + m * 1.7f) * 10.0f + slosh * (0.18f + mz * 0.28f)) + W * 2) % (W - 16) + 8;
            const int my = 34 + ((m * 37 + int(fmodf(ambientTime * (2.0f + float(layer) * 1.1f), 156.0f))) % 156) + mPy;
            const int minMoteY = std::max(30, int(waterSurfaceYAtDepth(float(mx), mz)) + 3);
            if (my < minMoteY || my >= 198) continue;
            const float tw = 0.45f + 0.55f * fastSin(ambientTime * (1.4f + (m % 3) * 0.4f) + m * 2.3f);
            if (layer == 2) {
                // Soft translucent foreground out-of-focus bokeh water-glints gliding IN FRONT of foreground fish!
                const float bokehPeak = clampf((3.2f + tw * 2.8f) * (1.0f - night * 0.25f), 1.4f, 5.5f);
                const int br = (m % 2 == 0) ? 4 : 3;
                drawRadialWatercolorGlow(p, mx, my, br, br, moteCol3D, bokehPeak);
                if (tw > 0.65f) blendPixel(p[my * W + mx], rgb(255, 255, 248), static_cast<unsigned>(bokehPeak));
            } else {
                const unsigned ma = static_cast<unsigned>(clampf((2.8f + mz * 3.8f) * tw * (1.0f - night * 0.35f), 1.0f, 7.0f));
                blendPixel(p[my * W + mx], moteCol3D, ma);
                if (layer == 1 && ma >= 5u && mx + 1 < W - 4) {
                    blendPixel(p[my * W + mx + 1], moteCol3D, ma / 2u);
                }
            }
        }
    };
    drawMarineSnowLayer(0);
    // PASS 0 (3D Back Layer): Far-depth fish (z < 0.34) genuinely swim BEHIND tall ribbon kelp, cobblestone cave & mid-water light veil!
    drawFishPass(0);
    // v30.0 Mid-Tank Translucent Volumetric Light Veil (between Pass 0 far fish and Pass 1/2 mid & foreground fish!)
    if (!batteryEcoActive && wonder.type != WonderType::RainRainbow && liveWeather != WeatherKind::Cloudy) {
        if (daylight > 0.42f && !quiet) {
            const uint16_t veilCol = warm > 0.25f ? rgb(255, 228, 178)
                                   : tankTheme == TankTheme::Sakura ? rgb(255, 238, 246)
                                   : tankTheme == TankTheme::Amber  ? rgb(255, 226, 168)
                                   : rgb(236, 254, 244);
            const uint32_t veilPack = packRgb565(veilCol);
            constexpr int vBaseX[2] = {104, 214};
            for (int r = 0; r < 2; ++r) {
                const float sway = fastSin(ambientTime * 0.42f + float(r) * 2.3f) * 8.0f;
                const int yStart = std::max(26, std::min(96, int(waterSurfaceYAt(float(vBaseX[r])) + 3.0f)));
                const float spanInv = 1.0f / float(std::max(32, 182 - yStart));
                for (int sy = yStart; sy < 182; sy += 2) {
                    const float frac = float(sy - yStart) * spanInv;
                    const float env = (frac < 0.12f ? (frac / 0.12f) : 1.0f) * (1.0f - frac) * (1.0f - frac * 0.40f);
                    const float fA = env * (liveWeather == WeatherKind::Clear ? 1.85f : 1.45f) * daylight;
                    if (fA < 0.24f) continue;
                    const int cx = int(float(vBaseX[r]) + sway + sunSlant3D * frac);
                    const int hw = 7 + int(frac * 15.0f);
                    const int x0 = std::max(0, cx - hw), x1 = std::min(W - 1, cx + hw);
                    if (x0 < x1) {
                        blendSpanDither2D(p + sy * W, x0, x1, sy, veilPack, fA);
                        if (sy + 1 < H) blendSpanDither2D(p + (sy + 1) * W, x0, x1, sy + 1, veilPack, fA);
                    }
                }
            }
        } else if (night > 0.48f) {
            int mcx = 258, mcy = 48;
            moonCenter(mcx, mcy);
            const bool superMoon = (currentHoliday() == HolidayKind::MidAutumn);
            const float mPhase = superMoon ? 0.50f : currentLunarPhase();
            if (superMoon || isFullMoonPhase(mPhase)) {
                const uint32_t mPack = packRgb565(superMoon ? rgb(255, 224, 152) : rgb(206, 232, 255));
                const float mSlant = -10.0f + slosh * 0.045f;
                const int surfMoonMid = std::max(int(waterSurfaceYAt(float(std::max(0, mcx - 20))) + 0.5f),
                                                 int(waterSurfaceYAt(float(std::min(W - 1, mcx + 20))) + 0.5f));
                const int yStart = std::max(mcy + 14, surfMoonMid + 4);
                const float spanInv = 1.0f / float(std::max(32, 196 - yStart));
                for (int sy = yStart; sy < 196; sy += 2) {
                    const float frac = float(sy - yStart) * spanInv;
                    const float fA = (1.0f - frac) * 1.25f * night;
                    if (fA < 0.24f) continue;
                    const int cx = mcx + int(frac * mSlant);
                    const int hw = 6 + int(frac * 14.0f);
                    const int x0 = std::max(4, cx - hw), x1 = std::min(W - 5, cx + hw);
                    if (x0 < x1) {
                        blendSpanDither2D(p + sy * W, x0, x1, sy, mPack, fA);
                        if (sy + 1 < H) blendSpanDither2D(p + (sy + 1) * W, x0, x1, sy + 1, mPack, fA);
                    }
                }
            }
        }
    }
    drawMarineSnowLayer(1);

    // Slender background ribbon kelp (grounded on 3D back sand ridge with continuous sand parallax & contact shadow!).
    const float windyGust = (liveWeather == WeatherKind::Windy && !quiet) ? sinf(ambientTime * 2.5f) * 7.5f : 0.0f;
    for (unsigned plant = 0; plant < sizeof(WaterPlants) / sizeof(WaterPlants[0]); ++plant) {
        const float minSandWp = sandBackHorizonY(float(waterPlantX[plant])) + 4.0f;
        const float wpGroundY = std::max(minSandWp, waterPlantY[plant]);
        const float wpLift = std::max(0.0f, wpGroundY - waterPlantY[plant]);
        const int wpPx = sandPxAt(wpGroundY);
        const int wpPy = sandPyAt(wpGroundY);
        const int rootX = waterPlantX[plant] + wpPx;
        const int rootY = int(waterPlantY[plant] + 0.5f) + wpPy;
        drawSandContact(rootX, int(wpGroundY + 0.5f) + wpPy + 2, 12, wpLift);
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
        drawSandLipOver(rootX, rootY + 3, 10, wpLift);
    }
    // Minimalist Desk Big Clock / Bedside Night Clock floats softly in water BEHIND foreground fish!
    if (pureViewMode == PureViewMode::BigClock) {
        drawBigDeskClock(p, *this, night);
    }
    // v8.0 Four Themes' Exclusive Hand-Painted Miniature Landmarks nestled firmly on the midground sand slope (x=124)!
    {
        const float lmGroundY = sandMidSlopeY(124.0f) + 1.0f;
        const int lmX = 124 + sandPxAt(lmGroundY);
        const int lmBotY = int(lmGroundY + 0.5f) + sandPyAt(lmGroundY);
        drawSandContact(lmX, lmBotY, 13, 0.0f);
        if (tankTheme == TankTheme::Sakura) {
            // Miniature mossy Japanese stone lantern (toro) with seamless watercolor warm honey-gold glow!
            const float lanPulse = 0.78f + 0.22f * fastSin(ambientTime * 2.6f);
            const float gPeak = (night > 0.35f ? 7.2f : 3.4f) * lanPulse;
            drawRadialWatercolorGlow(p, lmX, lmBotY - 16, 20, 18, rgb(255, 224, 152), gPeak);
            drawV4Sprite(p, v4_sprites::theme_sakura_lantern, lmX, lmBotY - 16, false, pRed, pGreen, pBlue);
        } else if (tankTheme == TankTheme::Aurora) {
            // Glowing pastel cyan-violet arctic ice crystal cluster with seamless radial ice-light aura!
            const float cryPulse = 0.72f + 0.28f * fastSin(ambientTime * 2.2f);
            const float cPeak = (night > 0.35f ? 7.0f : 3.8f) * cryPulse;
            drawRadialWatercolorGlow(p, lmX, lmBotY - 13, 21, 18, rgb(164, 242, 255), cPeak);
            drawV4Sprite(p, v4_sprites::theme_ice_crystal, lmX, lmBotY - 13, false, pRed, pGreen, pBlue);
        } else if (tankTheme == TankTheme::Amber) {
            // Retro brass café underwater oil lantern radiating seamless flickering candlelight!
            const float flk = 0.80f + 0.20f * fastSin(ambientTime * 5.8f);
            const float lPeak = (night > 0.35f ? 8.2f : 4.8f) * flk;
            drawRadialWatercolorGlow(p, lmX, lmBotY - 16, 26, 22, rgb(255, 214, 128), lPeak);
            drawV4Sprite(p, v4_sprites::theme_amber_lamp, lmX, lmBotY - 19, false, pRed, pGreen, pBlue);
        } else {
            // Sunlit shallow reef: swaying hand-painted pink-peach staghorn sea coral!
            const float cSway = fastSin(ambientTime * 1.4f) * 1.6f + tiltX * 2.5f;
            drawV4SpriteAnchored(p, v4_sprites::theme_coral, lmX, lmBotY, false, pRed, pGreen, pBlue, cSway, 0.5f, ambientTime * 2.0f);
        }
        drawSandLipOver(lmX, lmBotY - 1, 11, 0.0f);
    }
    // Cozy hand-drawn cobblestone cave with knock wobble, continuous depth parallax & grounded sand contact!
    const int knockShift = caveKnockBounce > 0.01f ? int(sinf(caveKnockBounce * 18.8f) * 2.5f * caveKnockBounce) : 0;
    const float caveMinBase = sandMidSlopeY(float(caveX)) + 1.0f;
    const float caveBaseY = std::max(caveMinBase, float(caveY + 25));
    const float caveLift = std::max(0.0f, caveBaseY - float(caveY + 25));
    const int cavePx = sandPxAt(caveBaseY);
    const int cavePy = sandPyAt(caveBaseY);
    const int caveDrawY = caveY + cavePy;
    drawSandContact(caveX + cavePx + knockShift, int(caveBaseY + 0.5f) + cavePy - 2, 34, caveLift);
    drawHotOrProp(0, prop_sprites::cave, caveX + cavePx + knockShift, caveDrawY + 25, pRed, pGreen, pBlue);
    drawSandLipOver(caveX + cavePx + knockShift, caveDrawY + 23, 30, caveLift);
    // v8.0 / v29.8 Cold-Weather Cozy Warm Hearth Glow softly shining inside the Stone Cave archway (seamless watercolor falloff!)
    if (isColdWeatherActive()) {
        const float hFlick = 0.82f + 0.18f * fastSin(ambientTime * 4.8f);
        const int hx = caveX + cavePx + knockShift + 1;
        const int hy = caveDrawY + 12;
        drawRadialWatercolorGlow(p, hx, hy, 18, 13, rgb(255, 168, 74), (night > 0.35f ? 9.5f : 6.2f) * hFlick);
        drawRadialWatercolorGlow(p, hx, hy + 2, 7, 5, rgb(255, 240, 174), (night > 0.35f ? 11.5f : 7.8f) * hFlick);
    }
    // v8.0 Sakura Theme Exclusive: Blossoming Sakura Branch arching gracefully over the Stone Cave crown!
    if (tankTheme == TankTheme::Sakura) {
        const int bx = clampf(float(caveX + cavePx + knockShift + 14), 26.0f, float(W - 22));
        const int by = caveDrawY - 17 + int(fastSin(ambientTime * 1.3f) * 1.2f);
        drawV4Sprite(p, v4_sprites::theme_sakura_branch, bx, by, false, pRed, pGreen, pBlue);
    }
    // v9.0 Snowy Outdoor Weather: Soft hand-painted crayon snow cap draped over the Stone Cave crown!
    if (liveWeather == WeatherKind::Snow) {
        const int scx = caveX + cavePx + knockShift;
        const int scy = caveDrawY - 15;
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
    }
    // If the user knocked on an occupied cave, ONLY show the peeking face while that exact resident is STILL Hidden inside!
    if (time < cavePeekUntil && !caveDragged && !caveSettling &&
        cavePeekFishIdx >= 0 && cavePeekFishIdx < activeFishCount &&
        fish[cavePeekFishIdx].activity == FishActivity::Hidden &&
        fish[cavePeekFishIdx].species == cavePeekSpecies) {
        const float rem = cavePeekUntil - time;
        const float out = rem > 2.4f ? (2.8f - rem) / 0.4f : rem < 0.45f ? rem / 0.45f : 1.0f;
        const int px = caveX + cavePx - 1 - int(clampf(out, 0.0f, 1.0f) * 8.0f);
        const int py = caveDrawY + 8 + int(sinf(time * 3.4f) * 1.5f);
        const auto *fc = fishCacheReady ? &fishCache[cavePeekSpecies] : nullptr;
        drawFish(p, cavePeekSpecies, px, py, -1, 0.86f, time * 2.5f,
                 fmodf(time, 2.2f) > 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 fRed, fGreen, fBlue, fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0);
        if (out > 0.65f) drawQuestionMark(p, px - 2, std::max(16, py - 20));
    }
    // Cute plump colorful pellets (drawn IN FRONT of back reef/cave so pellets never vanish behind the stone arch!).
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
    // Night-Exclusive Cute Glowing Lanternfish Visitor (mid-layer behind foreground seagrass, casts colored halo!)
    if (lantern.active) {
        const float pulseAmt = time < lantern.pulseUntil ? clampf((lantern.pulseUntil - time) / 1.4f, 0.0f, 1.0f) : 0.0f;
        drawLanternfish(p, int(lantern.x) + midBackPx, int(lantern.y) + midBackPy,
                        lantern.vx >= 0.0f ? 1 : -1, lantern.phase, lantern.bulbColor, pulseAmt, night, fRed, fGreen, fBlue);
    }
    // Interactive mid-foreground wonders (Nighttime Peeking Mermaid, Drift Bottle & rising Charm!).
    drawMidgroundWonder(p, night, fRed, fGreen, fBlue);

    // =========================================================================
    // v33.0 LIVE FOREGROUND BEACH TERRACE PARALLAX + SEABED SURFACE DECALS
    // =========================================================================
    // When tilting the aquarium, subtly shift the foreground sunlit beach terrace lip with fgSandPx/Y
    // so foreground sand visually glides in lockstep with props resting on it!
    if (fgSandPx != 0 || fgSandPy != 0) {
        const uint32_t fgCrestPack = packRgb565(night > 0.45f ? rgb(98, 126, 162) : rgb(255, 242, 200)) * 3u + 0x01004008u;
        const uint32_t fgSandPack = packRgb565(night > 0.45f ? rgb(68, 90, 124) : rgb(248, 228, 178)) * 2u + 0x01004008u;
        for (int ci = 0; ci < 160; ++ci) {
            const int x0 = ci * 2;
            const int ly = int(sandFrontLipY(float(x0 - fgSandPx)) + 0.5f) + fgSandPy;
            if (ly >= 206 && ly < H) {
                for (int k = 0; k < 2; ++k) {
                    uint16_t &cp = p[ly * W + x0 + k];
                    const uint32_t r = ((fgCrestPack + packRgb565(cp) * 13u) >> 4) & 0x07E0F81Fu;
                    cp = uint16_t(r | (r >> 16));
                }
            }
            const int yStart = std::max(210, ly + 1);
            for (int y = yStart; y < H; y += 2) {
                for (int k = 0; k < 2; ++k) {
                    uint16_t &sp = p[y * W + x0 + k];
                    const uint32_t r = ((fgSandPack + packRgb565(sp) * 14u) >> 4) & 0x07E0F81Fu;
                    sp = uint16_t(r | (r >> 16));
                }
            }
        }
    }
    // (1) Snowy weather frosted cream snow tufts along seafloor sand ridges
    if (liveWeather == WeatherKind::Snow) {
        const uint16_t snowHi = night > 0.45f ? rgb(194, 220, 244) : rgb(250, 254, 255);
        blendEllipse(p, 48 + fgSandPx, 229 + fgSandPy, 18, 3, snowHi, 5u);
        blendEllipse(p, 168 + fgSandPx, 231 + fgSandPy, 22, 3, snowHi, 5u);
        blendEllipse(p, 266 + fgSandPx, 229 + fgSandPy, 16, 3, snowHi, 5u);
    }
    // (2) v11.0 Daytime Underwater Caustics Light Net shimmering across the seabed sand (zero-overhead SWAR spans!)
    if (night < 0.55f) {
        const float cStrength = (1.0f - night / 0.55f) * (liveWeather == WeatherKind::Cloudy ? 0.52f : 1.0f);
        const unsigned caA = std::max(1u, static_cast<unsigned>(cStrength * 4.5f));
        const unsigned caInv = 16u - caA;
        const uint16_t caCol = tankTheme == TankTheme::Aurora ? rgb(198, 248, 255)
                             : tankTheme == TankTheme::Sakura ? rgb(255, 238, 242) : rgb(255, 250, 214);
        const uint32_t caPack = packRgb565(caCol) * caA + 0x01004008u;
        const float waveT = ambientTime * 1.45f + sloshVelocity * 0.008f;
        for (int cy = 206; cy <= 234; cy += 3) {
            const int ry = cy + sandPyAt(float(cy));
            if (ry < 200 || ry >= H) continue;
            uint16_t *row = p + ry * W;
            const float rowPh = float(cy - 206) * 0.24f + pitchSlosh * 0.03f;
            const int rowPx = sandPxAt(float(cy));
            for (int k = 0; k < 3; ++k) {
                const float baseX = 56.0f + float(k) * 98.0f + float(rowPx) + fastSin(waveT + rowPh + float(k) * 2.1f) * 22.0f + slosh * 0.85f;
                const int halfW = 11 + int(fastCos(waveT * 0.85f + float(k) * 1.7f - rowPh) * 5.0f);
                const int x0 = std::max(10, int(baseX) - halfW);
                const int x1 = std::min(W - 11, int(baseX) + halfW);
                if (x0 <= x1) blendSpanFast(row, x0, x1, caPack, caInv);
            }
        }
    }
    // (3) v27.1 Dreamy Nighttime Bioluminescent Star-Sand (5 delicate breathing twilight sand grains — brighter on Full Moon!)
    if (night > 0.45f) {
        static constexpr int starSandX[5] = {44, 108, 164, 228, 282};
        static constexpr int starSandY[5] = {224, 218, 232, 221, 230};
        const float nFade = clampf((night - 0.45f) / 0.35f, 0.0f, 1.0f);
        const bool fullMoonBoost = (currentHoliday() == HolidayKind::MidAutumn) || isFullMoonPhase(currentLunarPhase());
        for (int s = 0; s < 5; ++s) {
            const float wave = 0.5f + 0.5f * fastSin(ambientTime * (0.95f + float(s % 3) * 0.28f) + float(s) * 1.47f);
            const float glow = wave * wave * nFade * (fullMoonBoost ? 1.18f : 1.0f);
            if (glow < 0.14f) continue;
            const int sx = starSandX[s] + sandPxAt(float(starSandY[s]));
            const int sy = starSandY[s] + sandPyAt(float(starSandY[s]));
            if (sx < 4 || sx >= W - 4 || sy < 204 || sy >= H - 2) continue;
            const bool aqua = (s & 1) == 0;
            const uint16_t haloCol = aqua ? rgb(144, 232, 252) : rgb(255, 226, 152);
            const uint16_t coreCol = aqua ? rgb(232, 254, 255) : rgb(255, 252, 226);
            const unsigned ha = std::min(7u, std::max(1u, static_cast<unsigned>(glow * 4.5f)));
            const unsigned ca = std::min(15u, std::max(3u, static_cast<unsigned>(glow * 13.0f)));
            blendEllipse(p, sx, sy, fullMoonBoost ? 3 : 2, 1, haloCol, ha);
            blendPixel(p[sy * W + sx], coreCol, ca);
        }
    }
    // (4) v10.0 Night-Only Bioluminescent Sand Ripples & Footprints (glowing cyan-teal on seabed!)
    if (night > 0.35f) {
        const uint16_t bioOuter = rgb(58, 224, 246);
        const uint16_t bioCore = rgb(192, 255, 255);
        for (const auto &bs : bioSand) {
            if (!bs.active) continue;
            const float fade = clampf(1.0f - bs.age / 1.55f, 0.0f, 1.0f);
            const float grow = 1.0f + bs.age * 0.45f;
            const int bx = int(bs.x + 0.5f) + sandPxAt(bs.y);
            const int by = int(bs.y + 0.5f) + sandPyAt(bs.y);
            const int rx = std::max(3, int(bs.r * grow));
            const int ry = std::max(2, int(bs.r * 0.36f * grow));
            const unsigned aOut = std::max(1u, static_cast<unsigned>(fade * 8.5f));
            const unsigned aIn = std::max(1u, static_cast<unsigned>(fade * 13.0f));
            blendEllipse(p, bx, by, rx, ry, bioOuter, aOut);
            blendEllipse(p, bx, by, std::max(2, rx / 2), std::max(1, ry / 2), bioCore, aIn);
        }
    }
    // (5) Giant Pearl Clam warm luminous sand light pool spilled strictly on the sand floor under all props!
    if (propEnabled(PropClam) && clamGlowing) {
        const float clamMinY = sandMidSlopeY(clamX) + 2.0f;
        const float clamGroundY = std::max(clamMinY, clamY);
        const float liftFrac = clampf((clamGroundY - clamY) / 56.0f, 0.0f, 1.0f);
        if (liftFrac < 0.55f) {
            const int cx = int(clamX + 0.5f) + sandPxAt(clamGroundY);
            const int poolY = int(clamGroundY + 0.5f) + 1 + sandPyAt(clamGroundY);
            const float poolPeak = clampf(clamGlowStrength * (1.0f - liftFrac) * (5.2f + night * 2.8f), 2.0f, 7.8f);
            drawRadialWatercolorGlow(p, cx, poolY, 44, 11, clamLightCol, poolPeak);
        }
    }

    // =========================================================================
    // v33.0 UNIFIED DYNAMIC Y-SORTED 3D SEABED LAYER (Grass Clumps + All Props & Critters!)
    // True back-to-front depth occlusion, continuous sand-plane parallax, & grounded contact shadows!
    // =========================================================================
    const float zeroGLift = snowglobeLift();
    {
        enum class SeabedKind : uint8_t {
            Grass, Anemone, Clam, Chest, Eel, Treasure, Charm, Pearl, SpareShell, Hermit, FloorSnail, AirStone, Crab
        };
        struct SeabedItem {
            SeabedKind kind;
            uint8_t idx;
            int sortKey;
        };
        SeabedItem items[24]{};
        int itemCount = 0;
        const auto pushSeabed = [&](SeabedKind k, uint8_t idx, int groundY, int tie, bool liftedTop) {
            if (itemCount >= 24) return;
            items[itemCount++] = {k, idx, groundY * 24 + tie + (liftedTop ? 30000 : 0)};
        };
        for (int gi = 0; gi < GrassCount; ++gi) {
            const int gRoot = Grass[gi].root + int(grassY[gi] - Grass[gi].restY);
            pushSeabed(SeabedKind::Grass, uint8_t(gi), gRoot, gi, draggedGrass == gi);
        }
        if (propEnabled(PropAnemone)) pushSeabed(SeabedKind::Anemone, 0, int(anemoneY + 0.5f) + 4, 2, anemoneDragged);
        if (propEnabled(PropClam))    pushSeabed(SeabedKind::Clam, 0, int(clamY + 0.5f), 3, clamDragged);
        if (propEnabled(PropChest))   pushSeabed(SeabedKind::Chest, 0, int(chestY + 0.5f), 4, chestDragged);
        if (propEnabled(PropEels)) {
            for (int ei = 0; ei < GardenEelCount; ++ei) {
                pushSeabed(SeabedKind::Eel, uint8_t(ei), int(eels[ei].y + 0.5f), 5 + ei, false);
            }
        }
        if (treasure.active)          pushSeabed(SeabedKind::Treasure, 0, int(treasure.y + 0.5f), 8, false);
        for (int ci = 0; ci < SeabedCharmCount; ++ci) {
            if (isCharmEquipped(uint8_t(ci))) {
                pushSeabed(SeabedKind::Charm, uint8_t(ci), int(charms[ci].y + 0.5f) + 5, 9 + ci, draggedCharmIdx == ci);
            }
        }
        if (pearl.active)             pushSeabed(SeabedKind::Pearl, 0, int(pearl.floorY + 0.5f) + 1, 13, false);
        if (propEnabled(PropHermit) && hermit.spareActive) {
            pushSeabed(SeabedKind::SpareShell, 0, int(hermit.spareY + 0.5f), 14, false);
        }
        if (propEnabled(PropHermit))  pushSeabed(SeabedKind::Hermit, 0, int(hermit.y + 0.5f), 15, false);
        if (propEnabled(PropSnail) && snail.surface == 1 && !snail.falling && !snail.dragged) {
            pushSeabed(SeabedKind::FloorSnail, 0, int(snail.y + 0.5f) + 5, 16, false);
        }
        if (propEnabled(PropAirStone)) pushSeabed(SeabedKind::AirStone, 0, int(airStoneY + 0.5f) + 3, 17, airStoneDragged);
        if (propEnabled(PropCrab))    pushSeabed(SeabedKind::Crab, 0, int(crabY + 0.5f), 18, crabDragged);
        // Zero-allocation insertion sort back-to-front (smaller groundY in back -> larger groundY in front!)
        for (int a = 1; a < itemCount; ++a) {
            const SeabedItem key = items[a];
            int b = a - 1;
            while (b >= 0 && items[b].sortKey > key.sortKey) {
                items[b + 1] = items[b];
                --b;
            }
            items[b + 1] = key;
        }
        for (int ii = 0; ii < itemCount; ++ii) {
            const auto &it = items[ii];
            switch (it.kind) {
                case SeabedKind::Grass: {
                    const int i = int(it.idx);
                    const auto &patch = Grass[i];
                    const float curRootF = grassY[i] + float(grassRootOffset(i));
                    const float minSandRoot = sandMidSlopeY(float(grassX[i])) + 1.5f;
                    const float groundRefY = std::max(minSandRoot, curRootF);
                    const float liftPx = std::max(0.0f, groundRefY - curRootF);
                    const int gPx = sandPxAt(groundRefY);
                    const int gPy = sandPyAt(groundRefY);
                    const int patchX = grassX[i] + gPx;
                    const int root = int(curRootF + 0.5f) + gPy;
                    const int shadowY = int(groundRefY + 0.5f) + gPy + (i ? 2 : 1);
                    drawSandContact(patchX, shadowY, i ? 22 : 25, liftPx);
                    const float stirDist = fabsf(stirX - grassX[i]);
                    const float localStir = (stirEnergy > 0.08f && stirDist < 65.0f)
                        ? clampf(stirVx * 0.12f * stirEnergy * (1.0f - stirDist / 65.0f), -8.0f, 8.0f) : 0.0f;
                    const float swayTip = tiltX * (i ? 9.0f : 7.0f) + slosh * 0.14f + localStir + grassFishBrush[i] + windyGust * 0.55f;
                    const float phase = ambientTime * (i ? .82f : 1.02f) + i * 1.9f;
                    const int trimSink = plantEco[i].growth < 0.28f ? 3 : 0;
                    drawHotOrProp(i ? 2 : 1, i ? prop_sprites::grass_right : prop_sprites::grass_left,
                                  patchX, root + (i ? 6 : 5) + trimSink, pRed, pGreen, pBlue, false,
                                  swayTip, 2.0f, 2.4f, phase);
                    drawSandLipOver(patchX, root + (i ? 3 : 2), i ? 19 : 22, liftPx);
                    // v15.0/v17.0 Plump Crayon Seagrass Leaf Sprouts & Luminous Underwater Blossom!
                    {
                        const auto &pe = plantEco[i];
                        const float sproutF = clampf((pe.growth - 0.52f) / 0.48f, 0.0f, 1.0f);
                        const uint16_t ink = applyTint(rgb(56, 74, 92), pRed, pGreen, pBlue);
                        const uint16_t leafDark = applyTint(rgb(102, 172, 106), pRed, pGreen, pBlue);
                        const uint16_t leafCol = applyTint(rgb(142, 208, 124), pRed, pGreen, pBlue);
                        const uint16_t tipCol = applyTint(rgb(198, 238, 154), pRed, pGreen, pBlue);
                        const uint16_t dewHi = applyTint(rgb(242, 255, 226), pRed, pGreen, pBlue);
                        if (sproutF > 0.08f) {
                            const int spH = std::max(5, int(sproutF * 13.0f + 0.5f));
                            const int baseTopY = root - (i ? 50 : 41);
                            const int offs[3] = {i ? -9 : -11, i ? 1 : -1, i ? 9 : 10};
                            const float curls[3] = {-3.8f, 1.2f, 3.8f};
                            for (int s = 0; s < 3; ++s) {
                                const int hSub = s == 1 ? spH : std::max(4, (spH * 3) / 4);
                                const float bx = float(patchX + offs[s]) + swayTip * 0.58f;
                                const float bend = swayTip * 0.25f + curls[s] + fastSin(phase + float(s) * 1.15f) * 2.0f;
                                for (int pass = 0; pass < 2; ++pass) {
                                    for (int k = 1; k <= 5; ++k) {
                                        const float u = float(k) * 0.20f;
                                        const int lx = int(bx + bend * (u * u) + 0.5f);
                                        const int ly = std::max(38, baseTopY - int(float(hSub) * u + 0.5f));
                                        const int rx = (k <= 2) ? 2 : 1;
                                        const int ry = (k <= 3) ? 2 : 1;
                                        if (pass == 0) {
                                            ellipse(p, lx, ly, rx + 1, ry + 1, ink);
                                        } else {
                                            const uint16_t fc = (k <= 1) ? leafDark : (k >= 4 ? tipCol : leafCol);
                                            ellipse(p, lx, ly, rx, ry, fc);
                                        }
                                    }
                                }
                                ellipse(p, int(bx + 0.5f), baseTopY, 2, 2, leafDark);
                                const int tipX = std::max(2, std::min(W - 3, int(bx + bend + 0.5f)));
                                const int tipY = std::max(39, baseTopY - hSub);
                                p[tipY * W + tipX] = dewHi;
                            }
                        }
                        if (pe.bloomState > 0) {
                            float fx = 0, fy = 0;
                            plantTipPos(i, fx, fy);
                            const int cx = std::max(10, std::min(W - 10, int(fx + 0.5f) + gPx));
                            const int cy = std::max(38, std::min(H - 18, int(fy + 0.5f) + gPy));
                            const float pulse = 0.72f + 0.28f * fastSin(time * 3.8f + float(i) * 1.6f);
                            const uint16_t petalCol = tankTheme == TankTheme::Sakura ? rgb(255, 188, 214)
                                                    : tankTheme == TankTheme::Aurora ? rgb(174, 224, 255)
                                                    : tankTheme == TankTheme::Amber  ? rgb(255, 212, 146)
                                                    : rgb(255, 196, 174);
                            const uint16_t petalHi  = tankTheme == TankTheme::Aurora ? rgb(224, 248, 255) : rgb(255, 242, 232);
                            const uint16_t coreCol  = rgb(255, 232, 118);
                            const unsigned haloA = static_cast<unsigned>(clampf((4.5f + night * 5.0f) * pulse, 2.0f, 11.0f));
                            ellipse(p, cx - 2, cy + 4, 3, 2, ink);
                            ellipse(p, cx + 2, cy + 4, 3, 2, ink);
                            ellipse(p, cx - 2, cy + 4, 2, 1, leafCol);
                            ellipse(p, cx + 2, cy + 4, 2, 1, leafCol);
                            if (pe.bloomState == 1) {
                                blendEllipse(p, cx, cy, 8, 8, petalCol, haloA);
                                ellipse(p, cx, cy, 4, 5, ink);
                                ellipse(p, cx, cy, 3, 4, petalCol);
                                if (cx - 1 >= 0 && cy - 1 >= 0) p[(cy - 1) * W + (cx - 1)] = petalHi;
                            } else {
                                blendEllipse(p, cx, cy, 13, 12, petalCol, haloA);
                                const float rot = fastSin(phase * 0.8f) * 0.22f;
                                for (int k = 0; k < 5; ++k) {
                                    const float a = rot + float(k) * 1.256637f;
                                    const int px = cx + int(fastCos(a) * 4.4f);
                                    const int py = cy + int(fastSin(a) * 4.2f);
                                    ellipse(p, px, py, 3, 3, ink);
                                }
                                for (int k = 0; k < 5; ++k) {
                                    const float a = rot + float(k) * 1.256637f;
                                    const int px = cx + int(fastCos(a) * 4.4f);
                                    const int py = cy + int(fastSin(a) * 4.2f);
                                    ellipse(p, px, py, 2, 2, (k & 1) ? petalHi : petalCol);
                                }
                                ellipse(p, cx, cy, 3, 3, ink);
                                ellipse(p, cx, cy, 2, 2, coreCol);
                                if (cx - 1 >= 0 && cy - 1 >= 0) p[(cy - 1) * W + (cx - 1)] = rgb(255, 255, 244);
                            }
                        }
                        if (eggs.active && eggs.patch == uint8_t(i)) {
                            float ex = 0, ey = 0;
                            eggClusterPos(ex, ey);
                            const bool ready = eggs.progress >= 0.78f;
                            const bool jiggling = (time < eggs.jiggleUntil) || ready;
                            const float jigAmp = time < eggs.jiggleUntil ? 2.1f : (ready ? 1.1f : 0.0f);
                            const int jigX = jiggling ? int(fastSin(time * 20.0f) * jigAmp) : 0;
                            const int floatY = int(fastSin(time * 2.8f) * 1.1f);
                            const int cx = std::max(14, std::min(W - 14, int(ex + 0.5f) + gPx + jigX));
                            const int cy = std::max(44, std::min(H - 14, int(ey + 0.5f) + gPy + floatY));
                            const uint16_t spCol = applyTint(species[eggs.species].body, fRed, fGreen, fBlue);
                            const uint16_t auraCol = tankTheme == TankTheme::Aurora ? rgb(174, 232, 255)
                                                   : tankTheme == TankTheme::Sakura ? rgb(255, 214, 230)
                                                   : rgb(255, 244, 206);
                            const uint16_t aquaGlass = rgb(198, 244, 254);
                            const uint16_t rimIce = ready ? ((int(time * 5.0f) & 1) ? rgb(255, 224, 244) : rgb(206, 254, 240))
                                                          : rgb(228, 252, 255);
                            const uint16_t hiCol = rgb(255, 255, 255);
                            const float pulse = 0.72f + 0.28f * fastSin(time * 4.0f);
                            blendEllipse(p, cx, cy, 13, 12, auraCol,
                                         static_cast<unsigned>(clampf((4.5f + night * 4.8f) * pulse, 2.0f, 10.0f)));
                            ellipse(p, cx - 5, cy + 5, 5, 3, ink);
                            ellipse(p, cx + 5, cy + 5, 5, 3, ink);
                            ellipse(p, cx - 5, cy + 5, 4, 2, leafCol);
                            ellipse(p, cx + 5, cy + 5, 4, 2, leafCol);
                            ellipse(p, cx - 6, cy + 4, 2, 1, tipCol);
                            ellipse(p, cx + 6, cy + 4, 2, 1, tipCol);
                            blendEllipse(p, cx, cy, 8, 8, ink, 7u);
                            blendEllipse(p, cx, cy, 7, 7, aquaGlass, 9u);
                            blendEllipse(p, cx, cy - 1, 6, 6, rimIce, 5u);
                            if (eggs.progress < 0.38f) {
                                const int hr = pulse > 0.86f ? 3 : 2;
                                blendEllipse(p, cx, cy + 1, hr + 2, hr + 1, rgb(255, 228, 174), 9u);
                                ellipse(p, cx, cy + 1, hr, hr, spCol);
                                if (cx >= 1 && cy >= 1) p[(cy) * W + (cx - 1)] = hiCol;
                            } else {
                                const int glance = int(roundf(fastSin(time * 2.2f) * 0.7f));
                                const int tailWag = int(roundf(fastSin(time * (ready ? 14.0f : 6.5f)) * 1.1f));
                                ellipse(p, cx + 4, cy + 1 + tailWag, 2, 2, ink);
                                ellipse(p, cx + 4, cy + 1 + tailWag, 1, 1, spCol);
                                ellipse(p, cx - 1, cy + 1, 4, 3, ink);
                                ellipse(p, cx - 1, cy + 1, 3, 2, spCol);
                                blendEllipse(p, cx - 1, cy + 2, 2, 1, rgb(255, 246, 224), 10u);
                                const int e1x = cx - 2 + glance, e2x = cx + glance, eyP = cy;
                                if (eyP >= 0 && eyP < H) {
                                    if (e1x >= 0 && e1x < W) p[eyP * W + e1x] = ink;
                                    if (e2x >= 0 && e2x < W) p[eyP * W + e2x] = ink;
                                    if (eyP + 1 < H && e1x - 1 >= 0 && e1x - 1 < W) {
                                        p[(eyP + 1) * W + (e1x - 1)] = rgb(255, 168, 184);
                                    }
                                }
                            }
                            const int spPts[4][2] = {{-4, -3}, {-3, -4}, {-2, -5}, {-4, -1}};
                            for (int k = 0; k < 4; ++k) {
                                const int sx = cx + spPts[k][0], sy = cy + spPts[k][1];
                                if (sx >= 0 && sx < W && sy >= 0 && sy < H) p[sy * W + sx] = hiCol;
                            }
                            const int dx2 = cx + 8;
                            const int dy2 = cy - 5 + int(fastSin(time * 3.6f + 1.2f) * 1.4f);
                            if (dx2 < W - 3 && dy2 >= 36) {
                                blendEllipse(p, dx2, dy2, 3, 3, ink, 6u);
                                blendEllipse(p, dx2, dy2, 2, 2, aquaGlass, 10u);
                                p[(dy2 - 1) * W + (dx2 - 1)] = hiCol;
                            }
                        }
                    }
                    if (night > 0.15f) {
                        const float pulse = 0.65f + 0.35f * sinf(ambientTime * 1.5f + i * 2.1f);
                        const unsigned glowA = static_cast<unsigned>(clampf(night * pulse * 9.0f, 0.0f, 9.0f));
                        if (i == 1) {
                            const int buds[3][2] = {{-11, -24}, {1, -38}, {11, -33}};
                            for (const auto &b : buds) {
                                blendEllipse(p, patchX + b[0], root + 6 + b[1], 6, 6, rgb(252, 245, 184), glowA);
                            }
                        } else {
                            const int buds[3][2] = {{-12, -19}, {-2, -31}, {13, -20}};
                            for (const auto &b : buds) {
                                blendEllipse(p, patchX + b[0], root + 5 + b[1], 5, 5, rgb(255, 214, 198), glowA);
                            }
                        }
                    }
                    // Render any front-peeking or sleeping fish residing inside THIS grass clump at its exact depth!
                    for (int fi = 0; fi < activeFishCount; ++fi) {
                        const auto &f = fish[fi];
                        if (f.grassPatch != i) continue;
                        if (f.activity == FishActivity::PeekGrass) {
                            if (f.peekFront) {
                                const int fx = patchX + (f.grassSlot ? 6 : -5) + int(sinf(time * 2.4f + f.phase) * 1.5f);
                                const int fy = int(grassY[i]) + gPy - 11 + int(sinf(time * 3.8f + f.phase) * 1.8f);
                                const auto &sp = species[f.species];
                                const uint16_t ink = applyTint(rgb(39, 47, 78), fRed, fGreen, fBlue);
                                const uint16_t bodyCol = applyTint(sp.body, fRed, fGreen, fBlue);
                                const uint16_t finCol = applyTint(sp.fins, fRed, fGreen, fBlue);
                                const uint16_t cheekCol = applyTint(rgb(255, 166, 174), fRed, fGreen, fBlue);
                                const uint16_t whiteCol = applyTint(rgb(255, 253, 244), fRed, fGreen, fBlue);
                                const int finWig = int(sinf(time * 7.0f + f.phase) * 1.5f);
                                ellipse(p, fx - 10, fy + 1 + finWig, 3, 2, ink);
                                ellipse(p, fx - 10, fy + 1 + finWig, 2, 1, finCol);
                                ellipse(p, fx + 10, fy + 1 - finWig, 3, 2, ink);
                                ellipse(p, fx + 10, fy + 1 - finWig, 2, 1, finCol);
                                ellipse(p, fx, fy, 9, 7, ink);
                                ellipse(p, fx, fy, 8, 6, bodyCol);
                                blendEllipse(p, fx, fy - 3, 5, 2, whiteCol, 4);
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
                            const float cycle = fmodf(time * 0.48f + fi * 0.41f, 1.0f);
                            const int zx = patchX + (f.grassSlot ? 8 : -8) + int(sinf(cycle * 6.283f) * 2.5f);
                            const int zy = int(grassY[i]) + gPy - 24 - int(cycle * 14.0f);
                            const unsigned alpha = static_cast<unsigned>(clampf((1.0f - cycle) * 18.0f, 0.0f, 14.0f));
                            drawSleepZ(p, zx, zy, cycle > 0.5f, alpha, night);
                        }
                    }
                    break;
                }
                case SeabedKind::Anemone: {
                    const float aGroundY = std::max(sandMidSlopeY(anemoneX), anemoneY);
                    const float aLift = std::max(0.0f, aGroundY - anemoneY);
                    const int aPx = sandPxAt(aGroundY), aPy = sandPyAt(aGroundY);
                    const int ax = int(anemoneX + 0.5f) + aPx;
                    const int ay = int(anemoneY + 0.5f) + aPy;
                    drawSandContact(ax, int(aGroundY + 0.5f) + aPy + 3, 15, aLift);
                    const float bounce = anemoneBounce > 0.01f ? fastSin(anemoneBounce * 12.5f) * 3.8f * anemoneBounce : 0.0f;
                    const int squashY = anemoneBounce > 0.02f ? int(roundf(fastSin(anemoneBounce * 15.0f) * 3.0f * anemoneBounce)) : 0;
                    if (night > 0.35f) {
                        blendEllipse(p, ax, ay - 14, 18, 12, rgb(255, 186, 206), 2);
                    }
                    const float swayTip = tiltX * 4.5f + bounce + anemoneFishBrush * 0.85f;
                    drawV4SpriteAnchored(p, v4_sprites::anemone, ax, ay + 4, false, pRed, pGreen, pBlue,
                                         swayTip, 1.8f, ambientTime * 2.2f, H, squashY);
                    drawSandLipOver(ax, ay + 3, 12, aLift);
                    break;
                }
                case SeabedKind::Clam: {
                    const bool clamOpen = time < clamOpenUntil;
                    const bool pomoGrow = pomodoroActive();
                    const int bounceLift = clamBounce > 0.01f ? int(sinf(clamBounce * 3.14159f) * 4.5f) : 0;
                    const float cGroundY = std::max(sandMidSlopeY(clamX) + 2.0f, clamY);
                    const float cLift = std::max(0.0f, cGroundY - clamY) + float(bounceLift);
                    const int cPx = sandPxAt(cGroundY), cPy = sandPyAt(cGroundY);
                    const int cx = int(clamX + 0.5f) + cPx;
                    const int cy = int(clamY + 0.5f) + cPy;
                    drawSandContact(cx, int(cGroundY + 0.5f) + cPy - 1, 18, cLift);
                    drawPropSprite(p, (clamOpen || pomoGrow) ? getProp(5, prop_sprites::clam_open) : getProp(4, prop_sprites::clam_closed),
                                   cx, cy - bounceLift, pRed, pGreen, pBlue);
                    drawSandLipOver(cx, cy - 1, 15, cLift);
                    if (pomoGrow && !clamOpen) {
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
                    break;
                }
                case SeabedKind::Chest: {
                    const float tGroundY = std::max(sandMidSlopeY(chestX) + 2.0f, chestY);
                    const float tLift = std::max(0.0f, tGroundY - chestY);
                    const int tPx = sandPxAt(tGroundY), tPy = sandPyAt(tGroundY);
                    const int tcx = int(chestX + 0.5f) + tPx;
                    const int tcy = int(chestY + 0.5f) + tPy;
                    drawSandContact(tcx, int(tGroundY + 0.5f) + tPy + 1, 16, tLift);
                    drawTreasureChest(p, tcx, tcy, time < chestOpenUntil, time, night, pRed, pGreen, pBlue);
                    drawSandLipOver(tcx, tcy + 1, 13, tLift);
                    break;
                }
                case SeabedKind::Eel: {
                    const auto &e = eels[it.idx];
                    const int bx = int(e.x) + sandPxAt(e.y);
                    const int by = int(e.y) + sandPyAt(e.y);
                    blendEllipse(p, bx, by + 1, 5, 2, sceneColor(132, 110, 84), 9);
                    const bool nibbling = time < e.nibbleUntil;
                    const float nibAmt = nibbling ? fastSin(clampf((e.nibbleUntil - time) / 0.95f, 0.0f, 1.0f) * 3.14159f) : 0.0f;
                    const int h = int((e.maxH + nibAmt * 3.5f) * (1.0f - e.retract) + 0.5f);
                    if (h >= 3) {
                        const float lookAmt = nibbling ? clampf(e.nibbleDir * (1.0f + nibAmt * 0.6f), -1.2f, 1.2f)
                                                       : clampf(e.look, -1.0f, 1.0f);
                        const bool flipLeft = lookAmt < 0.0f;
                        const auto &eelSp = e.style ? v4_sprites::eel_striped : v4_sprites::eel_spotted;
                        const int visibleH = std::min(int(eelSp.height), h + 4);
                        const int eelBottomY = by + (int(eelSp.height) - visibleH);
                        const float swayTip = lookAmt * 1.55f + tiltX * 2.6f;
                        drawV4SpriteAnchored(p, eelSp, bx, eelBottomY, flipLeft, pRed, pGreen, pBlue,
                                             swayTip, 0.85f, e.phase, by);
                        blendEllipse(p, bx, by + 1, 4, 1, sceneColor(246, 224, 178), 10);
                    }
                    break;
                }
                case SeabedKind::Treasure: {
                    const int tx = int(treasure.x + 0.5f) + sandPxAt(treasure.y);
                    const int ty = int(treasure.y + 0.5f) + sandPyAt(treasure.y);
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
                    break;
                }
                case SeabedKind::Charm: {
                    const int ci = int(it.idx);
                    const auto &c = charms[ci];
                    const bool animNow = (c.animAge >= 0.0f);
                    const bool glintNow = (time < c.glintUntil);
                    const int bounceY = c.settleBounce > 0.01f ? -int(fastSin(c.settleBounce * 3.1415926f) * 3.6f) : 0;
                    const int hopY = ((animNow && (ci == 0 || ci == 1))
                        ? -int(sinf(clampf(c.animAge / 0.80f, 0.0f, 1.0f) * 3.14159f) * (ci == 0 ? 10.0f : 6.0f))
                        : 0) + bounceY;
                    const int snowLiftY = (zeroGLift > 0.01f && draggedCharmIdx != ci)
                        ? -int(zeroGLift * (22.0f + float(ci) * 3.5f) + fastSin(time * 4.5f + float(ci) * 1.4f) * 3.0f * zeroGLift)
                        : 0;
                    const int tiltWob = (!c.settling && draggedCharmIdx != ci && fabsf(tiltX) > 0.34f && (ci == 0 || ci == 3))
                        ? int(roundf(fastSin(time * 12.0f + float(ci)) * 1.2f)) : 0;
                    const int wobX = (animNow && ci == 3)
                        ? int(sinf(c.animAge * 24.0f) * 2.5f * clampf(1.0f - c.animAge / 0.8f, 0.0f, 1.0f))
                        : (animNow && ci == 0 ? int(sinf(c.animAge * 16.0f) * 2.0f) : 0)
                        + ((zeroGLift > 0.01f && draggedCharmIdx != ci) ? int(fastSin(time * 3.2f + float(ci) * 1.1f) * 6.0f * zeroGLift) : 0)
                        + tiltWob;
                    const float chGroundY = std::max(sandMidSlopeY(c.x) + 1.5f, c.y);
                    const float chLift = std::max(0.0f, chGroundY - c.y) + float(std::max(0, -(hopY + snowLiftY)));
                    const int chPx = sandPxAt(chGroundY), chPy = sandPyAt(chGroundY);
                    const int chX = int(c.x + 0.5f) + chPx + wobX;
                    const int chY = int(c.y + 0.5f) + chPy + hopY + snowLiftY;
                    drawSandContact(chX, int(chGroundY + 0.5f) + chPy + 4, 9, chLift);
                    if (ci < 3) {
                        const uint16_t glowCol = (animNow && ci == 2) ? rgb(156, 246, 178)
                                               : (animNow && ci == 1) ? rgb(255, 198, 224)
                                               : rgb(255, 246, 198);
                        const unsigned glowA = animNow ? 7u : glintNow ? 6u
                                             : (2u + unsigned(2.0f * (0.5f + 0.5f * sinf(ambientTime * 2.5f + float(ci)))));
                        blendEllipse(p, chX, chY, (animNow || glintNow) ? 13 : 8, (animNow || glintNow) ? 13 : 8, glowCol, glowA);
                        drawBottleCharm(p, chX, chY, uint8_t(ci), 16, 1, fRed, fGreen, fBlue);
                    } else {
                        blendEllipse(p, chX, chY - 4, (animNow || glintNow) ? 13 : 9, (animNow || glintNow) ? 15 : 11,
                                     rgb(255, 242, 184), animNow ? 6 : glintNow ? 5 : 2);
                        drawWonderSprite(p, wonder_sprites::bottle, chX, chY - 5, false, 16, 0, 0, 0, 0, 0, fRed, fGreen, fBlue);
                        if (animNow) {
                            const int floatY = std::max(24, chY - 22 - int(c.animAge * 9.0f));
                            drawFishMood(p, chX, floatY, c.bottleMood, time, night);
                        }
                    }
                    break;
                }
                case SeabedKind::Pearl: {
                    const int pPx = sandPxAt(pearl.floorY), pPy = sandPyAt(pearl.floorY);
                    const int px = int(pearl.x + 0.5f) + pPx;
                    const int py = int(pearl.y + 0.5f) + pPy;
                    const float depthT = clampf((pearl.floorY - 214.0f) / 21.0f, 0.0f, 1.0f);
                    const int outerR = depthT < 0.33f ? 4 : (depthT > 0.72f ? 6 : 5);
                    const int innerR = outerR - 1;
                    const int haloR = outerR + 3;
                    const float hopH = std::max(0.0f, pearl.floorY - pearl.y);
                    drawSandContact(px, int(pearl.floorY + 0.5f) + pPy + outerR - 1, outerR + 1, hopH);
                    blendEllipse(p, px, py, haloR, haloR, rgb(228, 246, 255), night > 0.4f ? 6 : 4);
                    ellipse(p, px, py, outerR, outerR, sceneColor(48, 52, 82));
                    ellipse(p, px, py, innerR, innerR, rgb(252, 240, 246));
                    const float orbR = float(innerR) * 0.55f;
                    const int gx = px + int(fastCos(pearl.rot) * orbR);
                    const int gy = py + int(fastSin(pearl.rot) * orbR);
                    const uint16_t iridCol = ((int(time * 4.0f) & 1) == 0) ? rgb(176, 242, 252) : rgb(255, 212, 232);
                    blendEllipse(p, gx, gy, 2, 2, iridCol, 11);
                    const int specOff = outerR >= 6 ? 2 : (outerR <= 4 ? 1 : 2);
                    ellipse(p, px - specOff, py - specOff, 1, 1, rgb(255, 255, 255));
                    if (outerR >= 6 && px + 1 >= 0 && px + 1 < W && py - 3 >= 0 && py - 3 < H) {
                        blendPixel(p[(py - 3) * W + (px + 1)], rgb(255, 255, 255), 10u);
                    }
                    break;
                }
                case SeabedKind::SpareShell: {
                    const int spx = int(hermit.spareX + 0.5f) + sandPxAt(hermit.spareY);
                    const int spy = int(hermit.spareY + 0.5f) + sandPyAt(hermit.spareY);
                    drawSandContact(spx, spy, 8, 0.0f);
                    const unsigned shimmer = 3u + unsigned(2.5f * (0.5f + 0.5f * fastSin(time * 5.0f)));
                    blendEllipse(p, spx, spy - 4, 10, 7, rgb(255, 246, 198), shimmer);
                    drawSpiralShell(p, spx, spy, hermit.spareStyle, -1, night, pRed, pGreen, pBlue);
                    break;
                }
                case SeabedKind::Hermit: {
                    const int hcx = int(hermit.x + 0.5f) + sandPxAt(hermit.y);
                    const int hcy = int(hermit.y + 0.5f) + sandPyAt(hermit.y);
                    drawSandContact(hcx, hcy, 10, 0.0f);
                    drawHermitCrab(p, hcx, hcy, hermit.facing >= 0.0f ? 1 : -1, hermit.shellStyle,
                                   time < hermit.hideUntil, time < hermit.danceUntil, time, night,
                                   pRed, pGreen, pBlue, hermit.hideUntil - time);
                    if (hermit.inspectUntil > time || (time < hermit.hideUntil && (hermit.hideUntil - time) < 1.0f)) {
                        drawQuestionMark(p, hcx, std::max(24, hcy - 19));
                    } else if (time < hermit.danceUntil) {
                        drawFishMood(p, hcx, std::max(24, hcy - 19), FishMood::Note, time, night);
                    } else if (hermitSleeping && time >= hermit.hideUntil) {
                        const float cyc = fmodf(time * 0.44f + 0.35f, 1.0f);
                        const int zx = hcx + 6 + int(fastSin(cyc * 6.283f) * 2.0f);
                        const int zy = std::max(28, hcy - 18 - int(cyc * 11.0f));
                        const unsigned za = static_cast<unsigned>(clampf((1.0f - cyc) * 16.0f, 0.0f, 13.0f));
                        drawSleepZ(p, zx, zy, cyc > 0.5f, za, night);
                    }
                    break;
                }
                case SeabedKind::FloorSnail: {
                    const bool tucked = time < snail.tuckedUntil;
                    const bool nibbling = !tucked && (time < snail.nibbleUntil);
                    const int nibBob = nibbling ? int(roundf(fastSin(snail.wavePhase * 1.4f) * 1.0f)) : 0;
                    const int sx = int(snail.x + 0.5f) + sandPxAt(snail.y);
                    const int sy = int(snail.y + 0.5f) + sandPyAt(snail.y) + nibBob;
                    drawSandContact(sx, sy + 2, 9, 0.0f);
                    const auto &sp = tucked ? v4_sprites::golden_snail_tucked : v4_sprites::golden_snail;
                    drawV4Sprite(p, sp, sx, sy - 4, snail.dir < 0, pRed, pGreen, pBlue);
                    if (tucked && (snail.tuckedUntil - time) < 1.2f) {
                        drawQuestionMark(p, clampf(float(sx), 14.0f, float(W - 14)), std::max(30, sy - 14));
                    } else if (time < snailFishMeetUntil && !tucked) {
                        drawQuestionMark(p, clampf(float(sx - 12), 16.0f, float(W - 16)), std::max(30, sy - 10));
                    }
                    break;
                }
                case SeabedKind::AirStone: {
                    const float asGroundY = std::max(sandMidSlopeY(airStoneX) + 2.0f, airStoneY);
                    const float asLift = std::max(0.0f, asGroundY - airStoneY);
                    const int asPx = sandPxAt(asGroundY), asPy = sandPyAt(asGroundY);
                    const int asx = int(airStoneX + 0.5f) + asPx;
                    const int asy = int(airStoneY + 0.5f) + asPy;
                    drawSandContact(asx, int(asGroundY + 0.5f) + asPy + 2, 13, asLift);
                    if (airStoneMode > 0 && !airStoneDragged) {
                        const unsigned fizzA = airStoneMode == 2 ? 5u : 3u;
                        blendEllipse(p, asx - 1, asy - 9, airStoneMode == 2 ? 12 : 9, 4, rgb(212, 248, 255), fizzA);
                    }
                    drawV4Sprite(p, v4_sprites::air_stone, asx, asy - 4, false, pRed, pGreen, pBlue);
                    drawSandLipOver(asx, asy + 2, 10, asLift);
                    break;
                }
                case SeabedKind::Crab: {
                    const bool lifted = crabDragged || crabSettling;
                    const bool shy = !lifted && time < crabShyUntil;
                    const bool walking = lifted || (!shy && crabPause <= 0.0f);
                    const bool waving = lifted || (!shy && time < crabWaveUntil) || crabHop > 0.22f;
                    const int walkBob = (!lifted && walking) ? int(fabsf(sinf(crabWalk * 6.0f)) * 1.4f) : 0;
                    const int hopLift = (!lifted && crabHop > 0.01f) ? int(sinf(crabHop * 3.14159f) * 6.0f) : 0;
                    const int shyDuck = shy ? 6 : 0;
                    const float crGroundY = std::max(sandMidSlopeY(crabX) + 6.0f, crabY);
                    const int crPx = sandPxAt(crGroundY), crPy = sandPyAt(crGroundY);
                    const int cx = int(crabX + 0.5f) + crPx;
                    const int bottomY = int(crabY + 0.5f) + crPy - walkBob - hopLift + shyDuck;
                    if (lifted) {
                        drawSandContact(cx, int(crGroundY + 0.5f) + crPy - 1, 13, std::max(0.0f, crGroundY - crabY));
                    }
                    const auto &crabSp = getProp(6, prop_sprites::crab);
                    drawAnimatedCrab(p, crabSp, cx, bottomY,
                                     walking, waving, shy, crabWalk, time, fRed, fGreen, fBlue,
                                     night, lightDirX3D, lifted);
                    // v33.1 Unified 3-Star Hat Wardrobe for Little Crab (100% identical to all 22 fish!):
                    // Unlocks once any resident reaches 3-star companionship; uses drawFishHat(crabHatStyle, isChristmas)
                    // supporting all 6 styles (0=Crown/auto-Xmas, 1=Bow, 2=Pirate, 3=Sprout, 4=None, 5=Santa), cycled by long-pressing Crab!
                    if (!shy && hasAny3StarSpecies() && crabHatStyle != 4u) {
                        const int hatY = std::max(28, bottomY - int(crabSp.height) + 4);
                        const bool flipHat = (crabDir < 0.0f);
                        const bool isXmasNow = (currentHoliday() == HolidayKind::Christmas);
                        drawFishHat(p, cx, hatY, crabHatStyle, isXmasNow, flipHat, 16u, fRed, fGreen, fBlue, fogCol3D, 0u);
                    }
                    if (shy) {
                        const int shyY = int(crabY + 0.5f) + crPy;
                        blendEllipse(p, cx, shyY - 1, 17, 5, sceneColor(246, 224, 178), 15);
                        blendEllipse(p, cx, shyY - 3, 13, 3, sceneColor(252, 236, 198), 11);
                    }
                    if (crabHop > 0.35f) {
                        drawExclamation(p, cx, std::max(12, bottomY - 24));
                    } else if (crabSleeping && !shy && !lifted) {
                        const float cyc = fmodf(time * 0.46f, 1.0f);
                        const int zx = cx + 7 + int(fastSin(cyc * 6.283f) * 2.2f);
                        const int zy = std::max(28, bottomY - 20 - int(cyc * 12.0f));
                        const unsigned za = static_cast<unsigned>(clampf((1.0f - cyc) * 16.0f, 0.0f, 13.0f));
                        drawSleepZ(p, zx, zy, cyc > 0.5f, za, night);
                    }
                    break;
                }
            }
        }
    }
    // Seabed Air Stone Rising Micro-Bubble Curtain & Tactile Sand Puffs (rise cleanly in front of seabed floor!)
    for (const auto &ab : airBubbles) {
        if (!ab.active) continue;
        const int bx = int(ab.x + 0.5f) + fgSandPx;
        const int by = int(ab.y + 0.5f) + fgSandPy;
        const int minAirY = std::max(24, int(waterSurfaceYAt(ab.x)) + 2);
        if (bx >= 3 && bx < W - 3 && by >= minAirY && by < H - 4) {
            if (ab.golden) {
                const int br = std::max(2, int(ab.r + 0.5f));
                blendEllipse(p, bx, by, br + 2, br + 2, rgb(255, 224, 132), night > 0.4f ? 4u : 3u);
                blendEllipse(p, bx, by, br, br, rgb(255, 240, 174), 11u);
                p[(by - 1) * W + (bx - 1)] = rgb(255, 254, 240);
            } else {
                drawBubble(p, bx, by, int(ab.r + 0.5f), night);
            }
        }
    }
    {
        const uint16_t puffOut = sceneColor(246, 224, 174);
        const uint16_t puffIn = sceneColor(255, 244, 212);
        for (const auto &sp : sandPuffs) {
            if (!sp.active) continue;
            const float fade = clampf(1.0f - sp.age / 1.35f, 0.0f, 1.0f);
            const float swell = 1.0f + sp.age * 0.55f;
            const int sx = int(sp.x + 0.5f) + fgSandPx;
            const int sy = int(sp.y + 0.5f) + fgSandPy;
            const int rx = std::max(2, int(sp.r * swell + 0.5f));
            const int ry = std::max(2, int(sp.r * 0.72f * swell + 0.5f));
            const unsigned aOut = std::max(1u, static_cast<unsigned>(fade * 6.0f));
            const unsigned aIn = std::max(1u, static_cast<unsigned>(fade * 9.0f));
            blendEllipse(p, sx, sy, rx, ry, puffOut, aOut);
            blendEllipse(p, sx, sy - 1, std::max(1, rx / 2), std::max(1, ry / 2), puffIn, aIn);
            if (fade > 0.28f && sx >= 2 && sx < W - 2 && sy >= 184 && sy < H - 2) {
                blendPixel(p[(sy - 1) * W + sx], puffIn, std::min(15u, aIn + 3u));
            }
        }
    }
    // PASS 2 (3D Front-Glass Layer): Close foreground fish (z >= 0.72) swim RIGHT IN FRONT of grass AND seabed props!
    drawFishPass(2);
    // v30.0 Foreground Out-of-Focus Bokeh Water-Glints gliding IN FRONT of foreground fish (glasses-free 3D parallax box!)
    drawMarineSnowLayer(2);
    // v15.0 Luminous Floating Blossom Pollen Motes & Trimmed Tender Green Leaves!
    for (const auto &pm : pollen) {
        if (!pm.active) continue;
        const int mx = int(pm.x + 0.5f), my = int(pm.y + 0.5f);
        if (mx < 3 || mx >= W - 3 || my < 24 || my >= H - 4) continue;
        const float fade = clampf((pm.ttl - pm.age) * 1.6f, 0.0f, 1.0f);
        if (pm.isLeaf) {
            const uint16_t ink = applyTint(rgb(39, 47, 78), pRed, pGreen, pBlue);
            const uint16_t leaf = applyTint(rgb(122, 218, 142), pRed, pGreen, pBlue);
            ellipse(p, mx, my, 3, 2, ink);
            ellipse(p, mx, my, 2, 1, leaf);
        } else {
            const uint16_t pCol = pm.hue == 1 ? rgb(255, 206, 228)
                                : pm.hue == 2 ? rgb(186, 242, 255)
                                : pm.hue == 3 ? rgb(255, 222, 152)
                                : (tankTheme == TankTheme::Aurora ? rgb(176, 236, 255) : rgb(255, 244, 178));
            const unsigned ga = std::max(1u, static_cast<unsigned>(fade * (night > 0.45f ? 9.0f : 7.0f)));
            blendEllipse(p, mx, my, 4, 4, pCol, ga);
            blendEllipse(p, mx, my, 2, 2, rgb(255, 255, 242), std::min(15u, ga + 5u));
        }
    }
    // v15.0 Independent Growing Hatchling Fry (0.40x newborn -> 0.58x graduating juvenile)!
    for (const auto &h : fry) {
        if (!h.active) continue;
        const auto *hfc = getFastFish(h.species);
        const int hPx = int((0.5f - h.z) * parallaxX * 15.0f);
        const int hPy = int((0.5f - h.z) * parallaxY * 9.0f);
        const int hx = int(h.x + 0.5f) + hPx;
        const int hy = int(h.y + 0.5f) + hPy;
        const float hScale = 0.40f + h.growth * 0.18f;
        const float spinRoll = time < h.spinUntil
            ? -(h.facing >= 0.0f ? 1.0f : -1.0f) * clampf((0.95f - (h.spinUntil - time)) / 0.95f, 0.0f, 1.0f) * 6.2831853f
            : 0.0f;
        const uint16_t fryAura = tankTheme == TankTheme::Aurora ? rgb(178, 236, 255)
                               : tankTheme == TankTheme::Sakura ? rgb(255, 216, 232)
                               : tankTheme == TankTheme::Amber  ? rgb(255, 234, 186)
                               : rgb(255, 248, 212);
        blendEllipse(p, hx, hy, 12, 9, fryAura, h.graduating ? 6u : 3u);
        drawFish(p, h.species, hx, hy, h.vx >= 0.0f ? 1 : -1, hScale, h.phase,
                 fmodf(time + h.phase * 0.15f, 4.8f) < 0.14f, 0.0f, 0.0f, 0.0f, h.vy, 0.0f,
                 fRed, fGreen, fBlue, hfc ? hfc->pixels : nullptr, hfc ? hfc->w : 0, hfc ? hfc->h : 0,
                 FishQuirk::None, false, h.facing, h.graduating ? EyeExpr::Starry : EyeExpr::Happy,
                 0, 0, 0.0f, false, 0.45f, 99.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 h.graduating, spinRoll, 0.0f, 0.0f, true, 0.0f, nullptr);
        if (h.graduating) {
            drawFishMood(p, hx + (h.vx >= 0.0f ? 8 : -8), std::max(14, hy - 14), FishMood::Heart, time, night);
        } else if (time < h.curiousUntil) {
            drawFishMood(p, hx + (h.vx >= 0.0f ? 7 : -7), std::max(14, hy - 13), FishMood::Question, time, night);
        }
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
        triangle(p, {bx - 4, by + 9}, {bx + 4, by + 9}, {bx, by + 15}, ink);
        roundedCard(p, bx - 13, by - 11, 26, 22, 8, ink);
        roundedCard(p, bx - 11, by - 9, 22, 18, 6, cream);
        triangle(p, {bx - 3, by + 8}, {bx + 3, by + 8}, {bx, by + 13}, cream);
        rect(p, bx - 5, by - 5, 10, 11, ink);
        rect(p, bx - 4, by - 4, 8, 9, rgb(240, 250, 254));
        rect(p, bx - 4, by - 1, 8, 6, waterCol);
        rect(p, bx - 3, by - 1, 6, 1, waterHi);
        rect(p, bx - 3, by + 1, 1, 3, waterHi);
        const int dy = int(sinf(time * 6.0f) * 1.5f);
        if (by - 7 + dy >= 1) p[(by - 7 + dy) * W + bx + 6] = waterCol;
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
    // Underwater seasonal ambience (Autumn sunken leaves, Winter bottom-corner frost filigree);
    // floating water-surface objects (lotus, duckweed, paper boat, ice floe, winter wafers, autumn surface leaves)
    // render directly on top of the live syArr waterline wave band below!
    drawSeasonDecorations(p, currentSeason(), ambientTime, slosh, night, pRed, pGreen, pBlue, lotusBlooming, tiltY);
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
            const int minSy = std::max(26, int(waterSurfaceYAt(float(sx)) + 3.0f));
            const float tw = 0.5f + 0.5f * fastSin(ambientTime * 3.8f + i * 2.1f);
            const unsigned a = static_cast<unsigned>(clampf(tw * 12.0f, 2.0f, 12.0f));
            if (sx >= 1 && sx < W - 1 && sy >= minSy && sy < H - 24) {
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
            if (ly < std::max(36, int(waterSurfaceYAt(float(lx)) + 8.0f)) || ly > 196) continue;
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
    // Tilt-Responsive Soft Glass Specular Glint (removed vertical side-edge lines for seamless open-water edges!)
    {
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
            const int fPy = int((0.5f - nf.z) * parallaxY * 10.5f);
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
        const bool tiltedOrSloshing = fabsf(slosh) > 0.45f || fabsf(pitchSlosh) > 0.45f || fabsf(tiltX) > 0.03f || fabsf(tiltY) > 0.06f || disturbance > 0.02f;
        const bool windySurf = (liveWeather == WeatherKind::Windy && !quiet);
        const bool rainSurf = (wonder.type == WonderType::RainRainbow && wonder.stage == 0) || liveWeather == WeatherKind::Rain;
        const float baseY = clampf(11.0f + pitchSlosh + fabsf(slosh) * 0.24f, 4.0f, 56.0f);
        const uint16_t airTint = night > 0.45f ? rgb(14, 28, 58) : sceneColor(238, 251, 255);
        const uint16_t backCol = night > 0.45f ? rgb(124, 178, 224) : sceneColor(178, 242, 246);
        const uint16_t foam = night > 0.45f ? rgb(196, 232, 250)
                            : isHotWeatherActive() ? rgb(208, 255, 248)
                            : warm > 0.30f ? rgb(255, 238, 212) : sceneColor(236, 254, 252);
        const uint16_t crest = night > 0.45f ? rgb(118, 176, 216)
                             : isHotWeatherActive() ? rgb(138, 246, 236) : sceneColor(168, 238, 244);
        const unsigned airA = tiltedOrSloshing ? (night > 0.45f ? 10u : 8u) : (night > 0.45f ? 2u : 1u);
        const unsigned backA = tiltedOrSloshing ? 7u : 4u;
        const unsigned foamA = tiltedOrSloshing ? 14u : (windySurf || rainSurf ? 10u : 8u);
        const unsigned crestA = tiltedOrSloshing ? 10u : (windySurf || rainSurf ? 6u : 4u);
        const unsigned refractA = tiltedOrSloshing ? 4u : 2u;
        const uint32_t airPack = packRgb565(airTint) * airA + 0x01004008u;
        const unsigned airInv = 16u - airA;
        const uint32_t backPack = packRgb565(backCol) * backA + 0x01004008u;
        const unsigned backInv = 16u - backA;
        const uint32_t foamPack = packRgb565(foam) * foamA + 0x01004008u;
        const unsigned foamInv = 16u - foamA;
        const uint32_t crestPack = packRgb565(crest) * crestA + 0x01004008u;
        const unsigned crestInv = 16u - crestA;
        const uint32_t refractPack = packRgb565(crest) * refractA + 0x01004008u;
        const unsigned refractInv = 16u - refractA;
        const float waveAmp = 1.15f + (windySurf ? 2.35f : 0.0f) + (rainSurf ? 1.10f : 0.0f)
                            + disturbance * 3.4f + std::min(2.6f, fabsf(sloshVelocity) * 0.055f)
                            + std::min(2.2f, fabsf(pitchSloshVelocity) * 0.055f);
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
        // Row-major Waterline + 3D Perspective Water-Surface Plane + Snell's Window ceiling renderer!
        // Leaning top backward (pitchSlosh > 0) opens up a wide shimmering 3D water surface plane you look down onto;
        // leaning top forward (pitchSlosh < 0) surges water to the top rim & expands glowing Snell's ceiling reflections!
        uint8_t syArr[160], syBackArr[160];
        int maxSy = 2;
        const float surfPlaneDepth = surfacePlaneDepth();
        for (int ci = 0; ci < 160; ++ci) {
            const int x = ci * 2;
            const float slope = (1.0f - 2.0f * float(x) / float(W - 1)) * slosh;
            const float fx = float(x);
            const float waveF = (fastSin(fx * 0.048f - waterWavePhase) + 0.42f * fastSin(fx * 0.095f + waterWavePhase * 1.35f)) * waveAmp;
            const float waveB = fastSin(fx * 0.042f + waterWavePhase * 0.72f + 1.4f) * (waveAmp * 0.75f);
            const int sy = std::max(2, std::min(108, int(baseY + slope + waveF + 0.5f)));
            const int syBack = std::max(1, std::min(sy - 1, int(baseY - surfPlaneDepth + slope * 0.85f + waveB + 0.5f)));
            syArr[ci] = static_cast<uint8_t>(sy);
            syBackArr[ci] = static_cast<uint8_t>(syBack);
            if (sy > maxSy) maxSy = sy;
        }
        const int snellH = 3 + int(clampf(std::max(0.0f, -pitchSlosh) * 0.72f + fabsf(slosh) * 0.04f, 0.0f, 11.0f));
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
                else if (zone == 5) blendSpanFast(row, x0, x1, refractPack, refractInv);
                else if (zone == 6) blendSpanFast(row, x0, x1, snell2, 14u);
                else if (zone == 7) blendSpanFast(row, x0, x1, snell1, 15u);
            }
        }
        // Shimmering perspective water-surface ripple highlights + back-wall rim when leaning backward opens the 3D water plane!
        if (surfPlaneDepth > 5.5f) {
            // Subtle crisp back-wall waterline edge along syBackArr so the far glass boundary reads cleanly!
            const unsigned backRimA = static_cast<unsigned>(clampf((surfPlaneDepth - 5.5f) * 0.45f + 2.0f, 2.0f, 7.0f));
            for (int x = 0; x < W; ++x) {
                const int by = int(syBackArr[x >> 1]);
                if (by >= 0 && by < H) blendPixel(p[by * W + x], foam, backRimA);
            }
            const uint32_t planeGlint = packRgb565(foam) * 5u + 0x01004008u;
            for (int r = 0; r < 8; ++r) {
                const int gx = (20 + r * 41 + int(fastSin(ambientTime * 1.1f + float(r) * 1.9f) * 14.0f + slosh * 0.35f) + W) % (W - 26) + 8;
                const int gci = std::max(0, std::min(159, gx >> 1));
                const int spanD = int(syArr[gci]) - int(syBackArr[gci]);
                if (spanD >= 5) {
                    const float dFrac = float((r * 3 + 1) % 7) / 7.0f;
                    const int gy = int(syBackArr[gci]) + 1 + int(dFrac * float(spanD - 2));
                    const int gl = int((8.0f + float(r % 3) * 4.0f) * (0.72f + 0.35f * dFrac));
                    if (gy >= 1 && gy < H) blendSpanFast(p + gy * W, gx, std::min(W - 2, gx + gl), planeGlint, 11u);
                }
            }
        }
        // v29.1/v29.5 True 3D Depth-Sorted Surface Floaters (all 6 floater kinds dynamically sorted back-to-front by
        // real depth Z, gliding smoothly across syBackArr..syArr with perspective scaling & vanishing-point convergence!)
        const float waterSlopeAngle = clampf(atan2f(-2.0f * slosh, float(W - 1)), -0.36f, 0.36f);
        const float openAmt = surfaceOpenAmount();
        const auto sampleSurfY = [&](int px, float z) -> int {
            const int ci = std::max(0, std::min(159, px >> 1));
            const float f = clampf(z, 0.0f, 1.0f);
            return int(float(syBackArr[ci]) + f * float(int(syArr[ci]) - int(syBackArr[ci])) + 0.5f);
        };
        const uint8_t curSeason = currentSeason();
        static constexpr int dwBaseX[4] = {46, 126, 208, 276};
        static constexpr int8_t dwCount[4] = {3, 2, 4, 3};
        static constexpr float dwZOff[4] = {-0.12f, 0.08f, -0.06f, 0.12f};
        static constexpr int wfBaseX[3] = {54, 178, 272};
        static constexpr int wfHalfW[3] = {9, 7, 9};
        static constexpr float wfZOff[3] = {-0.10f, 0.04f, 0.09f};

        const auto drawWaterlineLotus = [&](float rawLx, bool flipX, bool openLotus, float wobbleAmt, float lZ) {
            const float lScale = surfacePerspectiveScale(lZ);
            const int lx = int(clampf(surfacePerspectiveX(rawLx, lZ), 20.0f, float(W - 20)) + 0.5f);
            const int surfY = sampleSurfY(lx, lZ);
            const int ly = surfY + int(fastSin(ambientTime * 2.0f + (flipX ? 0.4f : 1.7f)) * 0.9f +
                                       fastSin(time * 16.0f) * wobbleAmt * 1.8f);
            const float lAngle = clampf(waterSlopeAngle * 0.72f + fastSin(time * 14.0f) * wobbleAmt * 0.13f, -0.28f, 0.28f);

            const uint16_t stemCol = night > 0.45f ? rgb(46, 108, 86) : rgb(78, 162, 102);
            const uint16_t rootCol = night > 0.45f ? rgb(62, 128, 108) : rgb(118, 194, 134);
            const int stemLen = std::max(10, int(16.0f * lScale + 0.5f));
            for (int k = 2; k <= stemLen; ++k) {
                const float sway = fastSin(ambientTime * 1.8f + float(k) * 0.24f + (flipX ? 1.1f : 0.0f)) * (1.2f + float(k) * 0.12f)
                                 + slosh * 0.04f * float(k) * 0.12f;
                const int sx = lx + int(sway);
                const int sy = ly + 3 + k;
                if (sx >= 2 && sx < W - 2 && sy >= 0 && sy < H) {
                    const unsigned a = static_cast<unsigned>(clampf(11.0f - float(k) * 0.58f, 2.0f, 11.0f));
                    blendPixel(p[sy * W + sx], stemCol, a);
                    if (k <= 9) blendPixel(p[sy * W + (sx + 1)], stemCol, a / 2u);
                }
                if (k >= 2 && k <= 9) {
                    const int r1 = lx - int(4.0f * lScale) - int(float(k) * 0.28f) + int(sway * 0.7f);
                    const int r2 = lx + int(5.0f * lScale) + int(float(k) * 0.24f) + int(sway * 0.7f);
                    const unsigned ra = static_cast<unsigned>(clampf(7.5f - float(k) * 0.72f, 1.0f, 7.0f));
                    if (r1 >= 1 && r1 < W - 1 && sy < H) blendPixel(p[sy * W + r1], rootCol, ra);
                    if (r2 >= 1 && r2 < W - 1 && sy < H) blendPixel(p[sy * W + r2], rootCol, ra);
                }
            }
            blendEllipse(p, lx, ly + std::max(2, int(4.0f * lScale)), std::max(8, int(14.0f * lScale)), 2, rgb(28, 72, 92), 4u);
            if (openLotus) {
                blendEllipse(p, lx + (flipX ? -3 : 3), ly + std::max(3, int(5.0f * lScale)), std::max(5, int(8.0f * lScale)), 2,
                             night > 0.45f ? rgb(216, 142, 174) : rgb(255, 198, 222), 4u);
                drawV4SpriteSurface(p, v4_sprites::lilypad_lotus, lx, ly, lAngle, flipX, pRed, pGreen, pBlue, lScale);
                const int gx = lx + (flipX ? -4 : 4) + int(fastSin(time * 2.4f) * 1.8f);
                const int gy = ly - std::max(6, int(10.0f * lScale)) - int(fastSin(time * 3.1f) * 1.0f);
                if (gx >= 2 && gx < W - 2 && gy >= 1 && gy < H - 2) {
                    blendPixel(p[gy * W + gx], rgb(255, 250, 206), 13u);
                    blendPixel(p[gy * W + (gx - 1)], rgb(255, 224, 152), 7u);
                    blendPixel(p[gy * W + (gx + 1)], rgb(255, 224, 152), 7u);
                }
                if (!flipX && lotusDragonflyResting()) {
                    const int dx = lx + std::max(4, int(6.0f * lScale + 0.5f));
                    const int dy = std::max(6, ly - std::max(6, int(8.0f * lScale + 0.5f)));
                    const uint16_t dInk = rgb(44, 52, 82);
                    const uint16_t dBody = rgb(252, 148, 122);
                    const uint16_t dTail = rgb(118, 220, 212);
                    const uint16_t dWing = rgb(236, 254, 255);
                    const int flap = (fmodf(time, 2.2f) < 0.55f) ? int(fastSin(time * 24.0f) * 2.0f) : 0;
                    blendEllipse(p, dx + 2, dy - 3 + flap / 2, 5, 1, dWing, 12u);
                    blendEllipse(p, dx + 4, dy - 2 - flap / 2, 4, 1, rgb(255, 244, 220), 10u);
                    for (int k = 1; k <= 8; ++k) {
                        const int tx = dx + k;
                        const int ty = dy - (k >= 6 ? 2 : (k >= 3 ? 1 : 0));
                        if (tx >= 0 && tx < W && ty >= 1 && ty < H - 1) {
                            blendPixel(p[(ty + 1) * W + tx], dInk, 10u);
                            p[ty * W + tx] = (k == 8) ? dInk : dTail;
                        }
                    }
                    ellipse(p, dx, dy, 2, 1, dInk);
                    if (dx >= 1 && dx < W - 1 && dy >= 0 && dy < H) {
                        p[dy * W + dx] = dBody;
                        p[dy * W + (dx - 1)] = dBody;
                    }
                    ellipse(p, dx - 3, dy, 2, 1, dInk);
                    if (dx - 3 >= 0 && dx - 3 < W && dy >= 0 && dy < H) {
                        p[dy * W + (dx - 3)] = rgb(255, 220, 152);
                    }
                    if (dx - 4 >= 0 && dx - 4 < W && dy >= 1 && dy < H) {
                        p[(dy - 1) * W + (dx - 3)] = rgb(255, 255, 255);
                    }
                }
            } else {
                const uint16_t padEdge = rgb(36, 86, 72);
                const uint16_t padDark = rgb(58, 132, 94);
                const uint16_t padMid  = rgb(86, 168, 114);
                const uint16_t padLite = rgb(124, 202, 142);
                const uint16_t budEdge = rgb(134, 76, 112);
                const uint16_t budDeep = rgb(206, 118, 156);
                const uint16_t budMid  = rgb(238, 168, 198);
                const uint16_t budTip  = rgb(254, 236, 244);
                const int padRx = std::max(8, int(13.0f * lScale + 0.5f));
                blendEllipse(p, lx + 2, ly - 3, std::max(6, int(9.0f * lScale)), 7, rgb(224, 176, 214), 3u);
                ellipse(p, lx, ly + 1, padRx, 3, padEdge);
                ellipse(p, lx, ly + 1, padRx - 1, 2, padDark);
                ellipse(p, lx - 2, ly, std::max(5, int(8.0f * lScale)), 1, padMid);
                ellipse(p, lx - 4, ly, std::max(3, int(4.0f * lScale)), 1, padLite);
                for (int dy = -1; dy <= 1; ++dy) {
                    const int nx = lx - (padRx - 3) + std::abs(dy) * 2;
                    const int py = ly + 1 + dy;
                    if (py >= 0 && py < H && nx >= 0 && nx + 1 < W) {
                        blendPixel(p[py * W + nx], rgb(26, 68, 108), 14u);
                        blendPixel(p[py * W + nx + 1], rgb(26, 68, 108), 12u);
                    }
                }
                const int bx = lx + 2;
                static constexpr int8_t budHW[8] = {0, 1, 2, 3, 4, 4, 3, 2};
                for (int r = 0; r < 8; ++r) {
                    const int py = ly - 7 + r;
                    if (py < 0 || py >= H) continue;
                    const int hw = std::max(0, int(float(budHW[r]) * lScale + 0.4f));
                    if (bx - hw - 1 >= 0) blendPixel(p[py * W + (bx - hw - 1)], budEdge, 12u);
                    if (bx + hw + 1 < W) blendPixel(p[py * W + (bx + hw + 1)], budEdge, 12u);
                    for (int dx = -hw; dx <= hw; ++dx) {
                        const uint16_t col = (r <= 1) ? budTip
                                           : (dx == 0 && r <= 4) ? budTip
                                           : (dx < 0 && r <= 5) ? budMid
                                           : (std::abs(dx) == hw && r >= 4) ? budDeep : budMid;
                        if (bx + dx >= 0 && bx + dx < W) p[py * W + (bx + dx)] = col;
                    }
                }
                if (ly - 8 >= 0 && bx >= 0 && bx < W) blendPixel(p[(ly - 8) * W + bx], budEdge, 11u);
                if (ly - 6 >= 0 && bx >= 0 && bx < W) p[(ly - 6) * W + bx] = rgb(255, 255, 255);
                for (int dx = -4; dx <= 4; ++dx) {
                    if (bx + dx >= 0 && bx + dx < W && ly + 1 >= 0 && ly + 1 < H) {
                        p[(ly + 1) * W + (bx + dx)] = (std::abs(dx) >= 3) ? padLite : padDark;
                    }
                }
            }
            drawWaterlineMeniscus(p, syArr, syBackArr, lx, std::max(8, int(13.0f * lScale)), lZ, foam, 9u, 2);
        };

        // Zero-allocation back-to-front depthZ sort across all active surface floaters!
        enum class SurfKind : uint8_t { Duckweed, FrostWafer, SummerLotus, BloomLotus, Boat, IceFloe, AutumnLeaf };
        struct SurfItem { SurfKind kind; uint8_t idx; float z; int sortKey; };
        SurfItem sItems[20]{};
        int sCount = 0;
        const auto pushSurf = [&](SurfKind k, uint8_t idx, float z, int tie) {
            if (sCount >= 20) return;
            sItems[sCount++] = {k, idx, z, int(z * 1000.0f) * 32 + tie};
        };
        if (curSeason == 0) {
            for (int c = 0; c < 4; ++c) pushSurf(SurfKind::Duckweed, uint8_t(c), clampf(floaterZ + dwZOff[c], 0.05f, 0.96f), c);
        }
        if (curSeason == 3) {
            for (int i = 0; i < 3; ++i) {
                if (tankTheme == TankTheme::Aurora && i == 1) continue;
                pushSurf(SurfKind::FrostWafer, uint8_t(i), clampf(floaterZ + wfZOff[i], 0.06f, 0.96f), 4 + i);
            }
        }
        if (curSeason == 1) {
            for (int i = 0; i < 2; ++i) {
                if (i == 1 && lotusBlooming) continue;
                pushSurf(SurfKind::SummerLotus, uint8_t(i), clampf(lotusZ + (i == 0 ? -0.06f : 0.0f), 0.18f, 0.92f), 7 + i);
            }
        }
        if (lotusBlooming) pushSurf(SurfKind::BloomLotus, 0, clampf(lotusZ, 0.18f, 0.92f), 9);
        if (boat.active) pushSurf(SurfKind::Boat, 0, floaterZ, 10);
        if (tankTheme == TankTheme::Aurora) pushSurf(SurfKind::IceFloe, 0, iceFloeZ, 11);
        for (int li = 0; li < int(sizeof(autumnLeaves) / sizeof(autumnLeaves[0])); ++li) {
            if (!autumnLeaves[li].active) continue;
            pushSurf(SurfKind::AutumnLeaf, uint8_t(li), clampf(floaterZ + (autumnLeaves[li].hue ? 0.08f : -0.07f), 0.05f, 0.96f), 12 + li);
        }
        for (int a = 1; a < sCount; ++a) {
            const SurfItem key = sItems[a];
            int b = a - 1;
            while (b >= 0 && sItems[b].sortKey > key.sortKey) {
                sItems[b + 1] = sItems[b];
                --b;
            }
            sItems[b + 1] = key;
        }
        for (int si = 0; si < sCount; ++si) {
            const auto &it = sItems[si];
            switch (it.kind) {
                case SurfKind::Duckweed: {
                    const int c = int(it.idx);
                    const uint16_t dwInk = night > 0.45f ? rgb(30, 56, 66) : rgb(44, 86, 68);
                    const uint16_t dwMid = night > 0.45f ? rgb(76, 146, 114) : rgb(112, 206, 124);
                    const uint16_t dwHi  = night > 0.45f ? rgb(118, 184, 146) : rgb(186, 244, 152);
                    const uint16_t dwRoot = night > 0.45f ? rgb(66, 126, 112) : rgb(108, 184, 134);
                    const float rawCx = clampf(float(dwBaseX[c]) + fastSin(ambientTime * 0.72f + float(c) * 1.9f) * 7.5f + slosh * 0.42f, 16.0f, float(W - 18));
                    const float cZ = it.z;
                    const float cScale = surfacePerspectiveScale(cZ);
                    const int cx = int(clampf(surfacePerspectiveX(rawCx, cZ), 14.0f, float(W - 16)) + 0.5f);
                    const int baseSy = sampleSurfY(cx, cZ);
                    const int n = dwCount[c];
                    for (int r = 0; r < n; ++r) {
                        const int rx0 = cx + int(float((r - 1) * 5) * cScale);
                        const int rootLen = std::max(3, int(float(4 + ((c + r) % 3)) * cScale));
                        for (int k = 1; k <= rootLen; ++k) {
                            const int px = rx0 + int(fastSin(ambientTime * 2.1f + float(c * 3 + r) + float(k) * 0.45f) * 1.2f);
                            const int py = baseSy + 1 + k;
                            if (px >= 1 && px < W - 1 && py >= 0 && py < H) {
                                blendPixel(p[py * W + px], dwRoot, std::max(2u, 7u - unsigned(k)));
                            }
                        }
                    }
                    for (int k = 0; k < n; ++k) {
                        const int rawOx = (k == 0) ? 0 : (k == 1 ? 6 : (k == 2 ? -5 : 10));
                        const int px = cx + int(float(rawOx) * cScale);
                        if (px < 6 || px >= W - 6) continue;
                        const int py = sampleSurfY(px, cZ) + ((k & 1) ? 1 : 0);
                        const int rw = std::max(2, int(float((k == 0) ? 4 : 3) * cScale + 0.5f));
                        const int rh = 2;
                        ellipse(p, px, py, rw + 1, rh, dwInk);
                        ellipse(p, px, py, rw, rh - 1, (k & 1) ? dwHi : dwMid);
                        if (py - 1 >= 0 && px - 1 >= 0) blendPixel(p[(py - 1) * W + (px - 1)], rgb(236, 255, 212), 11u);
                    }
                    if ((c & 1) == 0 && baseSy >= 2 && cx + 2 < W - 2) {
                        p[(baseSy - 1) * W + (cx + 1)] = rgb(255, 250, 224);
                        blendPixel(p[(baseSy - 2) * W + (cx + 1)], rgb(255, 232, 182), 10u);
                    }
                    drawWaterlineMeniscus(p, syArr, syBackArr, cx + 1, std::max(4, int(float(7 + n) * cScale)), cZ, foam, 7u, 1);
                    break;
                }
                case SurfKind::FrostWafer: {
                    const int i = int(it.idx);
                    const uint16_t iceEdge = night > 0.45f ? rgb(86, 152, 198)  : rgb(118, 192, 224);
                    const uint16_t iceFill = night > 0.45f ? rgb(172, 224, 250) : rgb(228, 249, 255);
                    const uint16_t iceRim  = night > 0.45f ? rgb(228, 248, 255) : rgb(255, 255, 255);
                    const uint16_t iceSub  = night > 0.45f ? rgb(78, 156, 206)  : rgb(138, 218, 244);
                    const bool xmasSparkle = (currentHoliday() == HolidayKind::Christmas || currentHoliday() == HolidayKind::NewYear);
                    const float rawWx = clampf(float(wfBaseX[i]) + fastSin(ambientTime * 0.48f + float(i) * 2.2f) * 10.0f + slosh * 0.55f, 18.0f, float(W - 18));
                    const float wZ = it.z;
                    const float wScale = surfacePerspectiveScale(wZ);
                    const int wx = int(clampf(surfacePerspectiveX(rawWx, wZ), 14.0f, float(W - 14)) + 0.5f);
                    const int wy = sampleSurfY(wx, wZ);
                    const int hw = std::max(4, int(float(wfHalfW[i]) * wScale + 0.5f));
                    blendEllipse(p, wx, wy + std::max(2, int(4.0f * wScale)), std::max(2, hw - 1), 2, iceSub, 7u);
                    blendEllipse(p, wx, wy + std::max(3, int(5.0f * wScale)), std::max(2, hw / 2), 2, iceSub, 5u);
                    for (int dx = -hw; dx <= hw; ++dx) {
                        const int px = wx + dx;
                        if (px < 1 || px >= W - 1) continue;
                        const int sy = sampleSurfY(px, wZ);
                        const int edge = hw - std::abs(dx);
                        if (sy - 2 >= 0 && edge >= 4) blendPixel(p[(sy - 2) * W + px], iceRim, 13u);
                        if (sy - 1 >= 0 && edge >= 1) blendPixel(p[(sy - 1) * W + px], edge >= 3 ? iceRim : iceFill, 14u);
                        if (sy >= 0 && sy < H) blendPixel(p[sy * W + px], edge >= 2 ? iceFill : iceEdge, 14u);
                        if (sy + 1 < H && edge >= 1) blendPixel(p[(sy + 1) * W + px], iceEdge, 11u);
                    }
                    if (wy >= 3 && wx >= 3 && wx < W - 3) {
                        const uint16_t glint = (xmasSparkle && (i & 1)) ? rgb(255, 240, 174) : rgb(255, 255, 255);
                        const float tw = 0.5f + 0.5f * fastSin(ambientTime * 3.2f + float(i) * 2.4f);
                        const unsigned ga = static_cast<unsigned>(clampf(8.0f + tw * 8.0f, 8.0f, 16.0f));
                        blendPixel(p[(wy - 2) * W + (wx - 2)], glint, ga);
                        if (ga >= 12u) {
                            blendPixel(p[(wy - 3) * W + (wx - 2)], glint, ga / 2u);
                            blendPixel(p[(wy - 2) * W + (wx - 3)], glint, ga / 2u);
                            blendPixel(p[(wy - 2) * W + (wx - 1)], glint, ga / 2u);
                        }
                    }
                    break;
                }
                case SurfKind::SummerLotus: {
                    static constexpr int summerXs[2] = {92, 262};
                    const int i = int(it.idx);
                    const float rawLx = clampf(float(summerXs[i]) + fastSin(ambientTime * 0.9f + float(i) * 2.3f) * 5.0f + slosh * 0.45f, 26.0f, float(W - 26));
                    drawWaterlineLotus(rawLx, i == 0, night < 0.55f, 0.0f, it.z);
                    break;
                }
                case SurfKind::BloomLotus: {
                    const float rawLx = clampf(262.0f + fastSin(ambientTime * 0.9f + 2.3f) * 5.0f + slosh * 0.45f, 28.0f, float(W - 28));
                    drawWaterlineLotus(rawLx, false, lotusOpenBlend >= 0.35f, lotusWobble, it.z);
                    break;
                }
                case SurfKind::Boat: {
                    const float bZ = it.z;
                    const float bScale = surfacePerspectiveScale(bZ);
                    const int bx = int(clampf(surfacePerspectiveX(boat.x, bZ), 14.0f, float(W - 14)) + 0.5f);
                    const int rockY = int(fastSin(boat.phase * 1.4f) * (0.9f + boat.rock * 2.2f));
                    const int hopOff = int(boat.hopY * bScale + 0.5f);
                    const int surfY = sampleSurfY(bx, bZ);
                    const int baseBy = std::min(124, std::max(6, surfY - 1 + rockY));
                    const int by = std::max(4, baseBy - hopOff);
                    const float boatDir = boat.vx < -0.5f ? -1.0f : 1.0f;
                    const float rockTilt = fastSin(boat.phase * 1.4f) * (0.05f + boat.rock * 0.16f);
                    const float hopPitch = clampf(-boat.hopVy * 0.0024f * boatDir, -0.18f, 0.18f);
                    const float boatAngle = clampf(waterSlopeAngle * 0.85f + rockTilt + hopPitch, -0.32f, 0.32f);
                    const uint32_t bRefPack = packRgb565(foam) * 5u + 0x01004008u;
                    const int wakeW = std::max(8, int(float(14 + (hopOff > 2 ? 5 : 0)) * bScale));
                    if (surfY + 4 < H) {
                        blendSpanFast(p + (surfY + 4) * W, std::max(2, bx - wakeW), std::min(W - 3, bx + wakeW), bRefPack, 11u);
                    }
                    if (surfY + 6 < H) {
                        const int w2 = std::max(5, int(9.0f * bScale));
                        blendSpanFast(p + (surfY + 6) * W, std::max(2, bx - w2), std::min(W - 3, bx + w2), packRgb565(foam) * 3u + 0x01004008u, 13u);
                    }
                    if (fabsf(boat.vx) > 3.0f && hopOff < 2) {
                        const int sternX = bx - int(boatDir * 15.0f * bScale);
                        const int wY = surfY + 2;
                        if (wY >= 0 && wY + 1 < H && sternX >= 6 && sternX < W - 6) {
                            const int s0 = std::max(2, std::min(sternX, sternX - int(boatDir * 10.0f * bScale)));
                            const int s1 = std::min(W - 3, std::max(sternX, sternX - int(boatDir * 10.0f * bScale)));
                            blendSpanFast(p + wY * W, s0, s1, packRgb565(foam) * 6u + 0x01004008u, 10u);
                        }
                    }
                    drawV4SpriteSurface(p, v4_sprites::paper_boat, bx, by, boatAngle, boat.vx < -0.5f, fRed, fGreen, fBlue, bScale);
                    if (hopOff <= 2) drawWaterlineMeniscus(p, syArr, syBackArr, bx, std::max(8, int(13.0f * bScale)), bZ, foam, 10u, 1);
                    break;
                }
                case SurfKind::IceFloe: {
                    const float iceX = clampf(iceFloeX, 64.0f, 226.0f);
                    const float iZ = it.z;
                    const float iScale = surfacePerspectiveScale(iZ);
                    const int ix = int(clampf(surfacePerspectiveX(iceX, iZ), 26.0f, float(W - 26)) + 0.5f);
                    const int surfY = sampleSurfY(ix, iZ);
                    const float wob = iceFloeWobble;
                    const int iy = std::max(6, surfY - std::max(1, int(2.0f * iScale + 0.5f)) +
                                            int(fastSin(ambientTime * 1.9f) * 0.9f + fastSin(time * 14.0f) * wob * 1.8f));
                    const float iceAngle = clampf(waterSlopeAngle * 0.72f + fastSin(time * 13.0f) * wob * 0.14f, -0.32f, 0.32f);
                    const uint16_t keelOuter = night > 0.45f ? rgb(56, 152, 198)  : rgb(104, 212, 238);
                    const uint16_t keelCore  = night > 0.45f ? rgb(98, 196, 232)  : rgb(166, 238, 252);
                    const uint16_t keelShade = night > 0.45f ? rgb(34, 108, 156)  : rgb(68, 174, 212);
                    const int keelRows = std::max(7, int(12.0f * iScale + 0.5f));
                    for (int r = 1; r <= keelRows; ++r) {
                        const int py = surfY + r;
                        if (py < 0 || py >= H) continue;
                        const int hw = std::max(3, int(float(19 - (r * 13) / keelRows) * iScale));
                        const int shift = int(fastSin(float(r) * 0.35f + waterWavePhase * 0.6f) * 0.7f - iceAngle * float(r) * 0.9f);
                        const int x0 = std::max(1, ix + shift - hw);
                        const int x1 = std::min(W - 2, ix + shift + hw);
                        const unsigned a = static_cast<unsigned>(clampf(8.5f - float(r) * (6.2f / float(keelRows)), 2.0f, 8.0f));
                        const int midX = ix + shift - hw / 4;
                        if (x0 <= midX) blendSpanFast(p + py * W, x0, midX, packRgb565(keelCore) * a + 0x01004008u, 16u - a);
                        if (midX + 1 <= x1) blendSpanFast(p + py * W, midX + 1, x1, packRgb565(r > keelRows / 2 ? keelShade : keelOuter) * a + 0x01004008u, 16u - a);
                    }
                    drawV4SpriteSurface(p, v4_sprites::theme_ice_floe, ix, iy, iceAngle, false, fRed, fGreen, fBlue, iScale);
                    drawWaterlineMeniscus(p, syArr, syBackArr, ix, std::max(12, int(20.0f * iScale)), iZ, foam, 11u, 1);
                    break;
                }
                case SurfKind::AutumnLeaf: {
                    const auto &lf = autumnLeaves[it.idx];
                    const float lfZ = it.z;
                    const float lfScale = surfacePerspectiveScale(lfZ);
                    const int lx = int(surfacePerspectiveX(lf.x, lfZ) + 0.5f);
                    if (lx < 7 || lx >= W - 7) break;
                    const int ly = std::max(4, std::min(H - 20, sampleSurfY(lx, lfZ) + int(fastSin(lf.phase) * 0.9f)));
                    const uint16_t ink  = applyTint(rgb(54, 42, 62), fRed, fGreen, fBlue);
                    const uint16_t lCol = lf.hue == 0 ? applyTint(rgb(234, 86, 62), fRed, fGreen, fBlue)
                                                      : applyTint(rgb(248, 198, 68), fRed, fGreen, fBlue);
                    const uint16_t lHi  = lf.hue == 0 ? applyTint(rgb(255, 162, 108), fRed, fGreen, fBlue)
                                                      : applyTint(rgb(255, 240, 148), fRed, fGreen, fBlue);
                    const uint16_t lSh  = lf.hue == 0 ? applyTint(rgb(184, 54, 44), fRed, fGreen, fBlue)
                                                      : applyTint(rgb(208, 150, 42), fRed, fGreen, fBlue);
                    blendEllipse(p, lx, ly + 3, std::max(4, int(6.0f * lfScale)), 1, lCol, 4u);
                    const auto setPx = [&](int px, int py, uint16_t col) {
                        if (px >= 0 && px < W && py >= 0 && py < H) p[py * W + px] = col;
                    };
                    if (lf.hue == 0) {
                        const int wing = std::max(3, int(4.0f * lfScale + 0.5f));
                        ellipse(p, lx, ly, wing, 2, ink);
                        ellipse(p, lx - wing, ly, 2, 1, ink);
                        ellipse(p, lx + wing, ly, 2, 1, ink);
                        ellipse(p, lx, ly - 2, 2, 1, ink);
                        ellipse(p, lx, ly, std::max(2, wing - 1), 1, lCol);
                        setPx(lx - wing, ly, lCol); setPx(lx - wing + 1, ly - 1, lHi);
                        setPx(lx + wing, ly, lSh);  setPx(lx + wing - 1, ly - 1, lCol);
                        setPx(lx, ly - 2, lHi);  setPx(lx - 1, ly - 1, lHi); setPx(lx, ly, lHi);
                        setPx(lx + wing + 1, ly + 1, ink); setPx(lx + wing + 2, ly + 1, lSh);
                    } else {
                        const int spW = std::max(2, int(3.0f * lfScale + 0.4f));
                        ellipse(p, lx - 2, ly - 1, spW, 2, ink);
                        ellipse(p, lx + 2, ly - 1, spW, 2, ink);
                        ellipse(p, lx, ly + 1, spW, 1, ink);
                        ellipse(p, lx - 2, ly - 1, std::max(1, spW - 1), 1, lHi);
                        ellipse(p, lx + 2, ly - 1, std::max(1, spW - 1), 1, lCol);
                        setPx(lx, ly, lSh); setPx(lx - 1, ly, lCol); setPx(lx + 1, ly, lSh);
                        blendPixel(p[std::max(0, ly - 2) * W + lx], foam, 11u);
                        setPx(lx, ly + 2, ink); setPx(lx + 1, ly + 3, lSh);
                    }
                    drawWaterlineMeniscus(p, syArr, syBackArr, lx, std::max(4, int(6.0f * lfScale)), lfZ, foam, 7u, 1);
                    break;
                }
            }
        }
        // v10.0 Golden-Hour Water-Skimming Pastel Dragonfly gliding gracefully above all floaters!
        if (dfly.active) {
            const int dx = int(dfly.x + 0.5f);
            const int dy = int(dfly.y + 0.5f);
            const int dir = dfly.dir >= 0 ? 1 : -1;
            const uint16_t dInk = rgb(44, 52, 82);
            const uint16_t dBody = rgb(252, 148, 122);
            const uint16_t dTail = rgb(118, 220, 212);
            const uint16_t dWing = rgb(236, 254, 255);
            const int flap = int(fastSin(dfly.wingPhase) * 5.0f);
            blendEllipse(p, dx - dir * 2, dy - 4 + flap / 2, 7, 2 + std::abs(flap) / 3, dWing, 11);
            blendEllipse(p, dx - dir * 4, dy - 3 - flap / 2, 6, 2, rgb(255, 240, 216), 9);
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
        // v29.4 Foreground Glass Waterline Rim Pass: when leaning backward opens the 3D water plane,
        // softly glaze the front-glass lip (syArr) IN FRONT of any distant receding floater's submerged keel/stem!
        if (openAmt > 0.14f) {
            const unsigned fgLipA = static_cast<unsigned>(clampf(openAmt * 9.0f, 2.0f, 9.0f));
            const unsigned fgCrestA = std::max(1u, fgLipA / 2u);
            for (int x = 0; x < W; ++x) {
                const int sy = int(syArr[x >> 1]);
                if (sy >= 0 && sy < H) blendPixel(p[sy * W + x], foam, fgLipA);
                if (sy + 1 >= 0 && sy + 1 < H) blendPixel(p[(sy + 1) * W + x], crest, fgCrestA);
            }
        }
        if (seasonKind() == SeasonKind::Winter) {
            const uint16_t snowCol = night > 0.45f ? rgb(192, 232, 255) : rgb(242, 252, 255);
            for (int sw = 0; sw < 10; ++sw) {
                const int sx = (18 + sw * 31 + int(fastSin(ambientTime * 0.55f + float(sw) * 1.4f) * 14.0f) + W) % W;
                const int sy = 28 + ((sw * 29 + int(ambientTime * (5.5f + float(sw % 3) * 1.6f))) % 148);
                const int minSy = std::max(28, int(syArr[std::max(0, std::min(159, sx >> 1))]) + 4);
                if (sy < minSy) continue;
                const unsigned sa = night > 0.45f ? 7u : 5u;
                blendPixel(p[sy * W + sx], snowCol, sa + 3u);
                if (sx > 1 && sx < W - 2 && sy > minSy && sy < H - 4) {
                    blendPixel(p[sy * W + (sx - 1)], snowCol, sa);
                    blendPixel(p[sy * W + (sx + 1)], snowCol, sa);
                    blendPixel(p[(sy - 1) * W + sx], snowCol, sa);
                    blendPixel(p[(sy + 1) * W + sx], snowCol, sa);
                }
            }
        }
        // v18.0 Fish-to-Fish Playful Shimmering Bubble Pass!
        if (bubblePass.active) {
            const int bpx = int(bubblePass.x + 0.5f), bpy = int(bubblePass.y + 0.5f);
            if (bpx >= 6 && bpx < W - 6 && bpy >= 30 && bpy < H - 12) {
                blendEllipse(p, bpx, bpy, 6, 6, rgb(212, 248, 255), 5u);
                drawBubble(p, bpx, bpy, 4, night);
            }
        }
        // Short-lived glossy bubbles rise from the sand when the tank is shaken (clipped cleanly below live waterline!).
        if (disturbance > .02f) {
            for (int i = 0; i < 14; ++i) {
                const float age = 1 - disturbance;
                const int x = 25 + (i * 71) % 259 + static_cast<int>(slosh);
                const int y = 203 - (i % 4) * 6 - static_cast<int>(age * (49 + i * 2));
                const int minY = std::max(22, int(syArr[std::max(0, std::min(159, x >> 1))]) + 3);
                if (x >= 4 && x < W - 4 && y >= minY) drawBubble(p, x, y, 2 + i % 3, night);
            }
        }
    }
    // Gentle feathered corner glass mist condensation patches (v29.6: seamless radial breath-fog falloff + glassy micro-beads!).
    {
        static constexpr float mBayer2[4] = {0.125f, 0.625f, 0.875f, 0.375f};
        for (const auto &m : mist) {
            if (m.density <= 0.02f) continue;
            const int mx = int(m.x), my = int(m.y);
            const int rx = std::max(8, int(m.rx * 1.08f));
            const int ry = std::max(8, int(m.ry * 1.04f));
            const float invRx2 = 1.0f / float(rx * rx);
            const float invRy2 = 1.0f / float(ry * ry);
            const float peakA = clampf(m.density * 6.8f, 1.4f, 6.8f);
            const uint16_t mistCol = sceneColor(226, 246, 246);
            const int y0 = std::max(0, my - ry), y1 = std::min(H - 1, my + ry);
            const int x0 = std::max(0, mx - rx), x1 = std::min(W - 1, mx + rx);
            for (int py = y0; py <= y1; ++py) {
                const float dy = float(py - my);
                const float ny2 = dy * dy * invRy2;
                if (ny2 >= 1.0f) continue;
                uint16_t *row = p + py * W;
                const int bRow = (py & 1) << 1;
                for (int px = x0; px <= x1; ++px) {
                    const float dx = float(px - mx);
                    const float t2 = dx * dx * invRx2 + ny2;
                    if (t2 >= 1.0f) continue;
                    const float inv = 1.0f - t2;
                    const unsigned ma = static_cast<unsigned>(peakA * inv * inv + mBayer2[bRow | (px & 1)]);
                    if (ma > 0u) blendPixel(row[px], mistCol, ma);
                }
            }
            // Delicate breathing condensation micro-beads inside the mist patch
            static constexpr int8_t dropOff[5][2] = {{-11, -7}, {9, -8}, {-6, 9}, {11, 5}, {1, -1}};
            const unsigned da = static_cast<unsigned>(clampf(m.density * 8.5f, 2.0f, 8.5f));
            for (int d = 0; d < 5; ++d) {
                const int dx = mx + dropOff[d][0];
                const int dy = my + dropOff[d][1];
                if (dx >= 2 && dx < W - 2 && dy >= 2 && dy < H - 2) {
                    blendPixel(p[(dy + 1) * W + dx], rgb(68, 114, 134), std::max(1u, da / 3u));
                    blendPixel(p[dy * W + dx], rgb(248, 254, 255), da);
                    blendPixel(p[(dy - 1) * W + (dx - 1)], rgb(255, 255, 255), std::min(14u, da + 3u));
                }
            }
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
    // v26.0 Foreground Near-Glass 3D Bokeh Depth Motes (strongest parallax plane -> instant naked-eye 3D depth on tilt!)
    {
        const uint16_t bokehCol = night > 0.45f ? rgb(156, 224, 255)
                                : tankTheme == TankTheme::Sakura ? rgb(255, 224, 238)
                                : tankTheme == TankTheme::Aurora ? rgb(174, 248, 255)
                                : rgb(255, 250, 212);
        for (int bm = 0; bm < 6; ++bm) {
            const float spd = 0.24f + float(bm % 3) * 0.08f;
            const int bx = (28 + bm * 52 + ultraFgPx + int(fastSin(ambientTime * spd + float(bm) * 1.9f) * 14.0f + slosh * 0.42f) + W * 2) % (W - 24) + 12;
            const int by = 48 + ((bm * 31 + int(fmodf(ambientTime * (1.8f + float(bm & 1) * 0.8f), 138.0f))) % 138) + ultraFgPy;
            const int minBy = std::max(34, int(waterSurfaceYAt(float(bx))) + 5);
            if (by < minBy || by > 202) continue;
            const float pulse = 0.45f + 0.55f * fastSin(ambientTime * (1.2f + float(bm) * 0.25f) + float(bm) * 2.1f);
            const unsigned ba = static_cast<unsigned>(clampf((3.2f + pulse * 2.4f) * (night > 0.45f ? 0.85f : 1.0f), 1.0f, 5.0f));
            blendEllipse(p, bx, by, 2 + (bm & 1), 2, bokehCol, ba);
            if (ba >= 3u) blendPixel(p[by * W + bx], rgb(255, 255, 248), std::min(12u, ba + 4u));
        }
    }
    // v7.0/v17.0/v29.3 Golden Mystery Snail (Walls / FrontGlass / Dragged / Bubble-Parachute; Floor snail already Y-sorted on seabed!)
    if (propEnabled(PropSnail) && (snail.surface != 1 || snail.falling || snail.dragged)) {
        const bool tucked = time < snail.tuckedUntil || snail.dragged;
        const bool nibbling = !tucked && !snail.falling && (time < snail.nibbleUntil);
        const int nibBob = nibbling ? int(roundf(fastSin(snail.wavePhase * 1.4f) * 1.0f)) : 0;
        const int chuteSway = snail.falling ? int(roundf(fastSin(snail.fallSpin) * 2.8f)) : 0;
        const int sx = int(snail.x + 0.5f) + chuteSway +
                       (snail.surface == 3 && !snail.falling && !snail.dragged ? ultraFgPx
                        : (snail.falling || snail.dragged ? 0
                           : (snail.surface == 0 ? nibBob : -nibBob)));
        const int sy = int(snail.y + 0.5f) +
                       (snail.surface == 3 && !snail.falling && !snail.dragged ? ultraFgPy : 0);
        const auto &sp = tucked ? v4_sprites::golden_snail_tucked : v4_sprites::golden_snail;
        if (snail.dragged) {
            drawV4Sprite(p, sp, sx, sy, snail.dir < 0, pRed, pGreen, pBlue);
        } else if (snail.falling) {
            // Spiral bubble-parachute descent: tiny glistening parachute bubbles right over her tucked shell!
            drawV4Sprite(p, sp, sx, sy - 4, snail.fallSpin > 3.14f && int(snail.fallSpin) & 1, pRed, pGreen, pBlue);
            drawBubble(p, sx - 3, std::max(28, sy - 14), 3, night);
            drawBubble(p, sx + 4, std::max(28, sy - 11), 2, night);
        } else if (snail.surface == 3) {
            // Front-Glass Inner Pane View: soft suction-foot pad pressed onto glass + golden shell behind!
            const int clampedX = std::max(16, std::min(W - 16, sx));
            const int clampedY = std::max(36, std::min(H - 16, sy));
            blendEllipse(p, clampedX, clampedY + 3, 12, 7, night > 0.45f ? rgb(146, 206, 232) : rgb(218, 250, 252), 4u);
            drawV4Sprite(p, sp, clampedX, clampedY - 2, snail.frontVx < 0.0f, pRed, pGreen, pBlue);
            // Soft translucent creamy-peach suction-foot underside clinging directly against the front glass!
            blendEllipse(p, clampedX, clampedY + 4, 8, 4, rgb(255, 224, 186), 9u);
            blendEllipse(p, clampedX, clampedY + 4, 5, 2, rgb(255, 242, 218), 10u);
            if (nibbling) {
                const int mx = clampedX + (snail.frontVx >= 0.0f ? 4 : -4);
                const int my = clampedY + 3 + nibBob;
                if (mx >= 2 && mx < W - 2 && my >= 28 && my < H - 2) {
                    blendEllipse(p, mx, my, 2, 1, rgb(224, 132, 138), 11u);
                }
            }
        } else if (snail.surface == 0) {
            drawV4SpriteWall(p, sp, sx, sy, snail.dir < 0 ? 0u : 1u, pRed, pGreen, pBlue);
        } else {
            drawV4SpriteWall(p, sp, sx, sy, snail.dir > 0 ? 2u : 3u, pRed, pGreen, pBlue);
        }
        if (tucked && !snail.falling && !snail.dragged && (snail.tuckedUntil - time) < 1.2f) {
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
    // v29.6 Cold-Weather Crystalline Ice-Fern Corner Filigree hugging the true 4 glass corners (temp <= 5°C, zero round blobs!)
    if (isColdWeatherActive()) {
        const uint16_t fIce  = rgb(236, 250, 255);
        const uint16_t fGlow = rgb(186, 230, 252);
        const uint32_t glowPack1 = packRgb565(fGlow) * 1u + 0x01004008u;
        const uint32_t glowPack2 = packRgb565(fGlow) * 2u + 0x01004008u;
        const uint32_t icePack3  = packRgb565(fIce)  * 3u + 0x01004008u;
        const auto putFrostPx = [&](int x, int y, uint16_t col, unsigned a) {
            if (x >= 0 && x < W && y >= 0 && y < H) blendPixel(p[y * W + x], col, a);
        };
        const int corners[4][2] = {{0, 0}, {W - 1, 0}, {0, H - 1}, {W - 1, H - 1}};
        // 3 delicate crystalline ice-fern fronds radiating along 20°, 45°, 70° from each corner!
        static constexpr float frondCos[3] = {0.94f, 0.707f, 0.342f};
        static constexpr float frondSin[3] = {0.342f, 0.707f, 0.94f};
        static constexpr int frondLen[3]   = {22, 19, 16};
        for (int c = 0; c < 4; ++c) {
            const int cx = corners[c][0], cy = corners[c][1];
            const int dx = (c & 1) ? -1 : 1;
            const int dy = (c >= 2) ? -1 : 1;
            // 1. Soft concave corner frost rime hugging the glass frame edge (tapers quadratically -> zero oval blobs!)
            for (int r = 0; r < 18; ++r) {
                const int py = cy + dy * r;
                if (py < 0 || py >= H) continue;
                const int rem = 18 - r;
                const int jagged = (((r * 5 + c * 3) & 3) - 1);
                const int outerW = std::max(1, (rem * rem) / 14 + (r < 5 ? 3 : 0) + jagged);
                const int midW   = std::max(0, outerW * 5 / 9);
                const int coreW  = std::max(0, outerW / 4);
                const int xA = cx;
                const int xOut = std::max(0, std::min(W - 1, cx + dx * outerW));
                const int xMid = std::max(0, std::min(W - 1, cx + dx * midW));
                const int xCor = std::max(0, std::min(W - 1, cx + dx * coreW));
                uint16_t *row = p + py * W;
                blendSpanFast(row, std::min(xA, xOut), std::max(xA, xOut), glowPack1, 15u);
                if (midW > 0)  blendSpanFast(row, std::min(xA, xMid), std::max(xA, xMid), glowPack2, 14u);
                if (coreW > 0) blendSpanFast(row, std::min(xA, xCor), std::max(xA, xCor), icePack3, 13u);
            }
            // 2. Branching frosted rime fern needles with paired tiny crystalline side-barbs!
            for (int f = 0; f < 3; ++f) {
                const int len = frondLen[f];
                for (int s = 2; s <= len; ++s) {
                    const float fx = float(cx) + float(dx) * frondCos[f] * float(s);
                    const float fy = float(cy) + float(dy) * frondSin[f] * float(s);
                    const int px = int(fx + 0.5f), py = int(fy + 0.5f);
                    const unsigned a = static_cast<unsigned>(clampf(9.2f - float(s) * (6.2f / float(len)), 2.5f, 9.0f));
                    putFrostPx(px, py, s < len / 2 ? fIce : fGlow, a);
                    if (s >= 5 && s <= len - 3 && (s % 4 == 1)) {
                        const int bLen = (len - s) > 7 ? 3 : 2;
                        for (int b = 1; b <= bLen; ++b) {
                            const unsigned ba = std::max(2u, a > unsigned(b + 2) ? (a - unsigned(b + 2)) : 2u);
                            putFrostPx(px + dx * int(frondCos[f] * float(b) - frondSin[f] * float(b) * 0.9f),
                                       py + dy * int(frondSin[f] * float(b) + frondCos[f] * float(b) * 0.9f), fIce, ba);
                            putFrostPx(px + dx * int(frondCos[f] * float(b) + frondSin[f] * float(b) * 0.9f),
                                       py + dy * int(frondSin[f] * float(b) - frondCos[f] * float(b) * 0.9f), fIce, ba);
                        }
                    }
                }
            }
            // 3. Delicate twinkling frost crystal starlets along the lacy corner fringe
            const float tw = 0.5f + 0.5f * fastSin(ambientTime * 2.1f + float(c) * 1.65f);
            const unsigned sa = 5u + static_cast<unsigned>(tw * 6.0f);
            const int sx = cx + dx * 12, sy = cy + dy * 11;
            putFrostPx(sx, sy, rgb(255, 255, 255), std::min(14u, sa + 2u));
            putFrostPx(sx - 1, sy, fIce, sa / 2u);
            putFrostPx(sx + 1, sy, fIce, sa / 2u);
            putFrostPx(sx, sy - 1, fIce, sa / 2u);
            putFrostPx(sx, sy + 1, fIce, sa / 2u);
        }
    }
    // v8.0 Underwater Hide-and-Seek Playful Peeking Clues at each unfound hiding spot!
    if (hideSeek.active) {
        const int spotX[4] = {caveX + midBackPx, grassX[0] + fgGrassPx, grassX[1] + fgGrassPx, int(anemoneX + 0.5f) + fgSandPx};
        const int spotY[4] = {caveY + 10 + midBackPy, int(grassY[0] + 0.5f) + 4 + fgGrassPy, int(grassY[1] + 0.5f) + 22 + fgGrassPy, int(anemoneY + 0.5f) - 10 + fgSandPy};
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
        uint16_t *const rippleRowBuf = reinterpret_cast<uint16_t *>(sharedDrawScratch);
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
