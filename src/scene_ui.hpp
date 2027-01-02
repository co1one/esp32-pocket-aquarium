// Pocket Crayon Aquarium — Top-bar HUD, popups, guide/grid, album, QR overlays, settings & diagnostics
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
    for (unsigned row = 0; row < label.rows; ++row) {
        const int py = y + int(label.yOff) + int(row);
        if (unsigned(py) >= unsigned(H)) continue;
        uint16_t *dstRow = p + py * W;
        const unsigned rowBit = row * label.w;
        for (unsigned col = 0; col < label.w; ++col) {
            const unsigned bit = rowBit + col;
            if (label.bits[bit >> 3] & (128 >> (bit & 7))) {
                const int px = x + int(col);
                if (unsigned(px) < unsigned(W)) dstRow[px] = color;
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
    // Exact zero-sqrtf incremental circle rim tracer using pre-packed RGB565 (touches only ~56 rim pixels!)
    const uint32_t rimMul = packRgb565(rimCol) * 13u + 0x01004008u;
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
            const int r0 = std::max(0, cx + rx0), r1 = std::min(W - 1, cx + ox);
            if (r0 <= r1) blendSpanFast(row, r0, r1, rimMul, 3u);
            const int l0 = std::max(0, cx - ox), l1 = std::min(W - 1, cx - std::max(1, rx0));
            if (l0 <= l1) blendSpanFast(row, l0, l1, rimMul, 3u);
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

static void drawGuideButton(uint16_t *p, bool hasDiscovery = false, float time = 0.0f) {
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
    // v27.1 Zero-text subtle warm coral-gold discovery glint dot (clears as soon as Guide opens!)
    if (hasDiscovery) {
        const float pulse = 0.55f + 0.45f * fastSin(time * 4.2f);
        const int dx = x + 10, dy = y - 10;
        blendEllipse(p, dx, dy, 4, 4, rgb(255, 206, 128), std::max(2u, static_cast<unsigned>(pulse * 7.0f)));
        ellipse(p, dx, dy, 3, 3, outline);
        ellipse(p, dx, dy, 2, 2, rgb(250, 116, 98));
        if (dx - 1 >= 0 && dy - 1 >= 0) p[(dy - 1) * W + (dx - 1)] = rgb(255, 250, 224);
    }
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
    static constexpr uint8_t symApos[7] = {0x0C,0x0C,0x08,0x00,0x00,0x00,0x00};
    static constexpr uint8_t symAmp[7]  = {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D};
    static constexpr uint8_t symBang[7] = {0x08,0x08,0x08,0x08,0x08,0x00,0x08};
    static constexpr uint8_t symLParen[7]={0x04,0x08,0x10,0x10,0x10,0x08,0x04};
    static constexpr uint8_t symRParen[7]={0x10,0x08,0x04,0x04,0x04,0x08,0x10};
    static constexpr uint8_t symComma[7]= {0x00,0x00,0x00,0x00,0x0C,0x04,0x08};
    static constexpr uint8_t symAt[7]   = {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E};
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
    else if (ch == '\'') rows = symApos;
    else if (ch == '&') rows = symAmp;
    else if (ch == '!') rows = symBang;
    else if (ch == '(') rows = symLParen;
    else if (ch == ')') rows = symRParen;
    else if (ch == ',') rows = symComma;
    else if (ch == '@') rows = symAt;
    if (!rows) return;
    for (int r = 0; r < 7; ++r) {
        for (int c = 0; c < 5; ++c) {
            if (rows[r] & (16 >> c)) rect(p, x + c * scale, y + r * scale, scale, scale, color);
        }
    }
}

static int asciiCharAdvance(char ch) {
    if (ch == ' ') return 3;
    if (ch == '.' || ch == ':' || ch == '\'' || ch == ',' || ch == '!' || ch == '(' || ch == ')') return 4;
    if (ch == '*') return 5;
    return 6;
}

static int asciiTextWidth(const char *text, int scale = 1) {
    int w = 0;
    for (const char *it = text; *it; ++it) w += asciiCharAdvance(*it) * scale;
    return w > scale ? w - scale : w;
}

static void drawAsciiText(uint16_t *p, int x, int y, const char *text, uint16_t color, int scale = 2) {
    int cx = x;
    for (const char *it = text; *it; ++it) {
        if (*it != ' ') drawAsciiChar(p, cx, y, *it, color, scale);
        cx += asciiCharAdvance(*it) * scale;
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

static void drawCameraButton(uint16_t *p, bool active) {
    // Unified 25x25 (r=12) frosted storybook camera pebble badge at x=79, y=21 (matches Brightness/Battery/Mute).
    const int cx = FishGuide::CameraX, cy = FishGuide::CameraY;
    const auto outline = rgb(44, 58, 92);
    const auto bg = active ? rgb(206, 246, 238) : rgb(255, 250, 232);
    drawFrostedCircleBadge(p, cx, cy, 12, outline, bg, 13u, false);
    // Crisp mini Polaroid camera glyph centered inside the frosted badge.
    rect(p, cx - 3, cy - 6, 7, 2, outline);
    roundedCard(p, cx - 7, cy - 4, 15, 11, 2, outline);
    ellipse(p, cx, cy + 1, 4, 4, rgb(153, 226, 241));
    ellipse(p, cx, cy + 1, 2, 2, outline);
    rect(p, cx - 2, cy - 1, 2, 2, rgb(255, 255, 246));
    rect(p, cx + 4, cy - 2, 2, 2, bg);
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
        pw = (mins < 0) ? std::max(74, timeW + 24) : 66;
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
            // Uncalibrated RTC gentle breathing amber beacon dot beside "点此校时"!
            const float pulse = 0.5f + 0.5f * fastSin(scene.time * 3.0f);
            const int dotX = std::max(px + 8, sx - 5);
            const int dotY = py + ph / 2;
            blendEllipse(p, dotX, dotY, 3, 3, rgb(246, 178, 72), static_cast<unsigned>(4.0f + pulse * 6.0f));
            ellipse(p, dotX, dotY, 1, 1, rgb(236, 146, 44));
            drawLabel(p, sx + 3, py + (ph - int(guide_text::lblUncalibrated.h)) / 2, guide_text::lblUncalibrated, subCol);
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

static void drawPomodoroPopup(uint16_t *p, const Scene &scene, int dyOff = 0) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t peach = rgb(255, 214, 194);
    const uint16_t coral = rgb(252, 172, 164);
    const uint16_t mint = rgb(174, 236, 206);
    const uint16_t sky = rgb(188, 234, 244);
    const uint16_t aquaBar = rgb(214, 242, 246);
    const uint16_t tealSub = rgb(44, 112, 128);
    // Cute crayon pointer up to top-center hub pill!
    triangle(p, {152, 33 + dyOff}, {145, 41 + dyOff}, {159, 41 + dyOff}, ink);
    roundedCard(p, 76, 40 + dyOff, 168, 180, 10, ink);
    roundedCard(p, 78, 42 + dyOff, 164, 176, 8, cream);
    if (43 + dyOff >= 0 && 43 + dyOff < H) span(p, 43 + dyOff, 86, 234, rgb(255, 254, 246));
    triangle(p, {152, 36 + dyOff}, {147, 43 + dyOff}, {157, 43 + dyOff}, cream);

    // Top live status strip: Date + Time + Real Weather & Temperature!
    roundedCard(p, 84, 46 + dyOff, 152, 19, 6, aquaBar);
    const int mins = scene.currentClockMinutes();
    const auto date = scene.calendarDate();
    char dtBuf[24];
    if (mins >= 0 && date.valid()) snprintf(dtBuf, sizeof(dtBuf), "%02u/%02u %02d:%02d", unsigned(date.month), unsigned(date.day), mins / 60, mins % 60);
    else if (mins >= 0) snprintf(dtBuf, sizeof(dtBuf), "%02d:%02d", mins / 60, mins % 60);
    else snprintf(dtBuf, sizeof(dtBuf), "--:--");
    drawAsciiText(p, 90, 52 + dyOff, dtBuf, ink, 1);

    if (scene.hasRealTemp()) {
        const WeatherKind wk = scene.liveWeatherKind();
        const auto &wxLbl = wk == WeatherKind::Clear ? guide_text::wxClear
                          : wk == WeatherKind::Cloudy ? guide_text::wxCloudy
                          : wk == WeatherKind::Rain ? guide_text::wxRain
                          : wk == WeatherKind::Snow ? guide_text::wxSnow
                          : wk == WeatherKind::Windy ? guide_text::wxWindy : guide_text::wxClear;
        const int iconW = wk != WeatherKind::Unknown ? 11 : 0;
        if (scene.hasDailyTempRange()) {
            char tBuf[20];
            snprintf(tBuf, sizeof(tBuf), "%d* %d~%d*",
                     int(scene.realTemperatureC()), int(scene.dailyTempMinC()), int(scene.dailyTempMaxC()));
            int tW = asciiTextWidth(tBuf, 1);
            if (iconW + tW > 74) {
                // Sub-zero ranges like "-12* -18~-6*" exceed the 74px header budget; fall back to compact "min~max*"!
                snprintf(tBuf, sizeof(tBuf), "%d~%d*", int(scene.dailyTempMinC()), int(scene.dailyTempMaxC()));
                tW = asciiTextWidth(tBuf, 1);
            }
            int rx = std::max(158, 232 - (iconW + tW));
            if (wk != WeatherKind::Unknown) {
                drawWeatherIcon(p, rx + 4, 55 + dyOff, wk, scene.isQuiet(), aquaBar);
                rx += 11;
            }
            drawAsciiText(p, rx, 52 + dyOff, tBuf, tealSub, 1);
        } else {
            char tBuf[8];
            snprintf(tBuf, sizeof(tBuf), "%d*", int(scene.realTemperatureC()));
            const int tW = asciiTextWidth(tBuf, 1);
            const int rightW = iconW + tW + 3 + int(wxLbl.w);
            int rx = 232 - rightW;
            if (wk != WeatherKind::Unknown) {
                drawWeatherIcon(p, rx + 4, 55 + dyOff, wk, scene.isQuiet(), aquaBar);
                rx += 11;
            }
            drawAsciiText(p, rx, 52 + dyOff, tBuf, tealSub, 1);
            drawLabel(p, rx + tW + 3, 46 + dyOff + (19 - int(wxLbl.h)) / 2, wxLbl, ink);
        }
    } else {
        drawLabel(p, 232 - int(guide_text::wxUnset.w), 46 + dyOff + (19 - int(guide_text::wxUnset.h)) / 2,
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
        roundedCard(p, bx, 68 + dyOff, 48, 26, 7, ink);
        roundedCard(p, bx + 2, 70 + dyOff, 44, 22, 5, cols[i]);
        drawLabel(p, bx + 2 + (44 - presets[i]->w) / 2, 70 + dyOff + (22 - presets[i]->h) / 2, *presets[i], ink);
    }

    // Row 2 (y=100..125): [结束计时] when active OR [泡茶短时 / 番茄专注] mode toggle when idle + [纯净画框 / 退出纯净]
    const bool pureOn = scene.pureView() != PureViewMode::Off;
    const auto &pvLbl = pureOn ? guide_text::btnExitPure : guide_text::btnPureView;
    const bool anyTimerActive = scene.pomodoroActive() || scene.pomodoroInBreak();
    const auto &leftLbl = anyTimerActive ? guide_text::btnStopTimer
                        : (shortM ? guide_text::btnFocusMode : guide_text::btnShortMode);
    const uint16_t leftBg = anyTimerActive ? coral
                          : (shortM ? rgb(196, 238, 242) : rgb(255, 240, 186));
    roundedCard(p, 84, 100 + dyOff, 72, 25, 7, ink);
    roundedCard(p, 86, 102 + dyOff, 68, 21, 5, leftBg);
    drawLabel(p, 86 + (68 - leftLbl.w) / 2, 102 + dyOff + (21 - leftLbl.h) / 2, leftLbl, ink);
    roundedCard(p, 164, 100 + dyOff, 72, 25, 7, ink);
    roundedCard(p, 166, 102 + dyOff, 68, 21, 5, pureOn ? peach : sky);
    drawLabel(p, 166 + (68 - pvLbl.w) / 2, 102 + dyOff + (21 - pvLbl.h) / 2, pvLbl, ink);

    // Row 3 (y=131..156): [刷新天气] (left) + [手机配网] (right)
    roundedCard(p, 84, 131 + dyOff, 72, 25, 7, ink);
    roundedCard(p, 86, 133 + dyOff, 68, 21, 5, rgb(186, 232, 248));
    drawLabel(p, 86 + (68 - guide_text::btnRefreshWx.w) / 2, 133 + dyOff + (21 - guide_text::btnRefreshWx.h) / 2,
              guide_text::btnRefreshWx, ink);
    roundedCard(p, 164, 131 + dyOff, 72, 25, 7, ink);
    roundedCard(p, 166, 133 + dyOff, 68, 21, 5, mint);
    drawLabel(p, 166 + (68 - guide_text::btnWifiPortal.w) / 2, 133 + dyOff + (21 - guide_text::btnWifiPortal.h) / 2,
              guide_text::btnWifiPortal, ink);

    // Row 4 (y=162..187): [激光逗鱼] (left) + [呼吸放松] (right)
    roundedCard(p, 84, 162 + dyOff, 72, 25, 7, ink);
    roundedCard(p, 86, 164 + dyOff, 68, 21, 5, scene.laserActive() ? coral : rgb(255, 216, 224));
    drawLabel(p, 86 + (68 - guide_text::btnLaser.w) / 2, 164 + dyOff + (21 - guide_text::btnLaser.h) / 2,
              guide_text::btnLaser, ink);
    roundedCard(p, 164, 162 + dyOff, 72, 25, 7, ink);
    roundedCard(p, 166, 164 + dyOff, 68, 21, 5, scene.breathingActive() ? mint : rgb(218, 226, 252));
    drawLabel(p, 166 + (68 - guide_text::btnBreath.w) / 2, 164 + dyOff + (21 - guide_text::btnBreath.h) / 2,
              guide_text::btnBreath, ink);

    // Row 5 (y=191..214): One-Tap Instant Polaroid Snap into 12-photo permanent FFat album!
    roundedCard(p, 84, 191 + dyOff, 152, 23, 7, ink);
    roundedCard(p, 86, 193 + dyOff, 148, 19, 5, rgb(255, 238, 184));
    const int snapTotW = 14 + 4 + int(guide_text::btnInstantSnap.w);
    const int snapX = 86 + (148 - snapTotW) / 2;
    roundedCard(p, snapX, 198 + dyOff, 13, 9, 2, ink);
    roundedCard(p, snapX + 1, 199 + dyOff, 11, 7, 1, rgb(186, 234, 246));
    rect(p, snapX + 4, 196 + dyOff, 5, 2, ink);
    ellipse(p, snapX + 6, 202 + dyOff, 2, 2, ink);
    ellipse(p, snapX + 6, 202 + dyOff, 1, 1, cream);
    drawLabel(p, snapX + 17, 193 + dyOff + (19 - int(guide_text::btnInstantSnap.h)) / 2,
              guide_text::btnInstantSnap, ink);
}

static void drawBrightnessPopup(uint16_t *p, const Scene &scene, int dyOff = 0) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t card = rgb(255, 250, 236);
    const uint16_t trackBg = rgb(226, 235, 236);
    const uint16_t fill = scene.isQuiet() ? rgb(132, 196, 238) : rgb(255, 212, 104);
    // Small crayon pointer connecting visually up to the brightness button at x=18.
    triangle(p, {18, 34 + dyOff}, {11, 42 + dyOff}, {25, 42 + dyOff}, ink);
    roundedCard(p, 4, 40 + dyOff, 34, 164, 10, ink);
    roundedCard(p, 6, 42 + dyOff, 30, 160, 8, card);
    triangle(p, {18, 37 + dyOff}, {13, 43 + dyOff}, {23, 43 + dyOff}, card);
    // Vertical recessed capsule track (y=50..172, knob travel 54..168).
    const int tx = 15, ty = 50 + dyOff, tw = 12, th = 122;
    roundedCard(p, tx - 1, ty - 1, tw + 2, th + 2, 6, ink);
    roundedCard(p, tx, ty, tw, th, 5, trackBg);
    const float norm = scene.brightnessNormalized();
    const int fillH = std::max(8, int((th - 2) * norm + 0.5f));
    roundedCard(p, tx + 1, ty + th - 1 - fillH, tw - 2, fillH, 4, fill);
    const int knobY = int(168.0f - norm * 114.0f + 0.5f) + dyOff;
    ellipse(p, tx + tw / 2, knobY, 7, 7, ink);
    ellipse(p, tx + tw / 2, knobY, 5, 5, rgb(255, 253, 244));
    ellipse(p, tx + tw / 2, knobY, 2, 2, fill);
    // Centered live percentage readout at bottom of popup.
    char buf[8];
    const int len = snprintf(buf, sizeof(buf), "%u%%", unsigned(scene.brightness()));
    const int textW = std::max(0, len * 6 - 1);
    drawAsciiText(p, 6 + (30 - textW) / 2, 184 + dyOff, buf, ink, 1);
}

static void drawVolumePopup(uint16_t *p, const Scene &scene, int dyOff = 0) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t card = rgb(255, 250, 236);
    const uint16_t trackBg = rgb(226, 235, 236);
    const bool muted = scene.isMuted() || scene.volume() == 0;
    const uint16_t fill = muted ? rgb(198, 210, 214) : rgb(114, 212, 186);
    // Small crayon pointer connecting visually up to the speaker button at x=239.
    triangle(p, {239, 34 + dyOff}, {232, 42 + dyOff}, {246, 42 + dyOff}, ink);
    roundedCard(p, 216, 40 + dyOff, 46, 184, 10, ink);
    roundedCard(p, 218, 42 + dyOff, 42, 180, 8, card);
    triangle(p, {239, 37 + dyOff}, {234, 43 + dyOff}, {244, 43 + dyOff}, card);
    // Vertical volume capsule track (y=48..146, knob travel 52..142).
    const int tx = 233, ty = 48 + dyOff, tw = 12, th = 98;
    roundedCard(p, tx - 1, ty - 1, tw + 2, th + 2, 6, ink);
    roundedCard(p, tx, ty, tw, th, 5, trackBg);
    const float norm = scene.volumeNormalized();
    if (norm > 0.01f) {
        const int fillH = std::max(8, int((th - 2) * norm + 0.5f));
        roundedCard(p, tx + 1, ty + th - 1 - fillH, tw - 2, fillH, 4, fill);
    }
    const int knobY = int(142.0f - norm * 90.0f + 0.5f) + dyOff;
    ellipse(p, tx + tw / 2, knobY, 7, 7, ink);
    ellipse(p, tx + tw / 2, knobY, 5, 5, rgb(255, 253, 244));
    ellipse(p, tx + tw / 2, knobY, 2, 2, fill);
    // Centered live volume percentage readout.
    char buf[8];
    const int len = snprintf(buf, sizeof(buf), "%u%%", unsigned(scene.volume()));
    const int textW = std::max(0, len * 6 - 1);
    drawAsciiText(p, 218 + (42 - textW) / 2, 151 + dyOff, buf, muted ? rgb(156, 166, 174) : ink, 1);
    // Dedicated 1-tap Mute / Unmute button!
    const int mx = 239, my = 174 + dyOff;
    const uint16_t mFill = muted ? rgb(252, 210, 204) : rgb(186, 238, 218);
    const uint16_t mAccent = muted ? rgb(224, 92, 86) : rgb(52, 144, 156);
    ellipse(p, mx, my, 11, 11, ink);
    ellipse(p, mx, my, 9, 9, mFill);
    drawSpeakerGlyph(p, mx, my, muted, scene.volume(), ink, mAccent);
    // Quick 1-tap Soundscape Switcher Pill right below Mute (暖流 / 雨夜 / 音盒 / 晶钵 / 留声 / 无声)!
    const auto am = scene.ambientMode();
    const auto &amLbl = am == AmbientMode::OceanFlow ? guide_text::ambShortFlow
                      : am == AmbientMode::RainNight ? guide_text::ambShortRain
                      : am == AmbientMode::MusicBox ? guide_text::ambShortBox
                      : am == AmbientMode::CrystalBowl ? guide_text::ambShortBowl
                      : am == AmbientMode::Jukebox ? guide_text::ambShortJuke : guide_text::ambShortOff;
    const uint16_t amFill = am == AmbientMode::Off ? rgb(228, 236, 236)
                          : am == AmbientMode::OceanFlow ? rgb(174, 228, 238)
                          : am == AmbientMode::RainNight ? rgb(186, 210, 246)
                          : am == AmbientMode::CrystalBowl ? rgb(214, 222, 255)
                          : am == AmbientMode::Jukebox ? rgb(255, 234, 172) : rgb(255, 224, 178);
    roundedCard(p, 221, 192 + dyOff, 36, 24, 7, ink);
    roundedCard(p, 223, 194 + dyOff, 32, 20, 5, amFill);
    drawLabel(p, 223 + (32 - int(amLbl.w)) / 2, 194 + dyOff + (20 - int(amLbl.h)) / 2, amLbl, ink);
    // v16.0 Quick Next-Track button right next to Jukebox pill!
    if (am == AmbientMode::Jukebox) {
        roundedCard(p, 178, 192 + dyOff, 38, 24, 7, ink);
        roundedCard(p, 180, 194 + dyOff, 34, 20, 5, rgb(186, 244, 218));
        drawLabel(p, 180 + (34 - int(guide_text::btnNextTrack.w)) / 2,
                  194 + dyOff + (20 - int(guide_text::btnNextTrack.h)) / 2, guide_text::btnNextTrack, ink);
    }
}

void drawAquarium(uint16_t *pixels, const Scene &scene, const PowerStatus *power,
                  FishGuide::Popup activePopup, FishGuide::PressedBtn pressedBtn,
                  float pinchCharge, int pinchX, int pinchY, bool pinchActive, float popupEase,
                  bool skipSceneDraw) {
    if (!skipSceneDraw) scene.draw(pixels, false);
    // Crisp contracting warm-gold scatter-food charge ring (outlined noinline to keep hot HUD I-Cache tiny!)
    if ((pinchCharge > 0.01f || pinchActive) && activePopup == FishGuide::Popup::None &&
        pinchX >= 8 && pinchX < W - 8 && pinchY >= 34 && pinchY < H - 8) [&]() __attribute__((noinline)) {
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
    }();
    // Keep left/right HUD hidden when opening the Pomodoro/PureView popup in Pure Viewing Mode!
    const bool showHud = scene.hudVisible()
        || activePopup == FishGuide::Popup::Brightness
        || activePopup == FishGuide::Popup::Volume;
    scene.drawHearts(pixels);
    const int popDy = -int((1.0f - clampf(popupEase, 0.0f, 1.0f)) * 14.0f + 0.5f);
    if (activePopup == FishGuide::Popup::Brightness) drawBrightnessPopup(pixels, scene, popDy);
    else if (activePopup == FishGuide::Popup::Volume) drawVolumePopup(pixels, scene, popDy);
    else if (activePopup == FishGuide::Popup::Pomodoro) drawPomodoroPopup(pixels, scene, popDy);
    if (showHud) {
        drawBrightnessButton(pixels, scene.isQuiet(),
                             activePopup == FishGuide::Popup::Brightness || pressedBtn == FishGuide::PressedBtn::Bright);
        drawBatteryButton(pixels, power, scene.time);
        drawCameraButton(pixels, scene.polaroidFrameActive());
        if (pressedBtn == FishGuide::PressedBtn::Battery) blendEllipse(pixels, 49, 21, 11, 11, rgb(255, 240, 172), 6);
        drawGuideButton(pixels, scene.hasUnreadDiscovery(), scene.time);
        if (pressedBtn == FishGuide::PressedBtn::Guide) blendEllipse(pixels, 301, 21, 11, 11, rgb(255, 246, 206), 6);
        drawQuietButton(pixels, scene.isQuiet());
        if (pressedBtn == FishGuide::PressedBtn::Quiet) blendEllipse(pixels, 270, 21, 11, 11, rgb(255, 246, 206), 6);
        drawMuteButton(pixels, scene.isMuted(), scene.volume(),
                       activePopup == FishGuide::Popup::Volume || pressedBtn == FishGuide::PressedBtn::Sound);
    }
    if (scene.clockPillVisible() || activePopup == FishGuide::Popup::Pomodoro) {
        drawBubbleClock(pixels, scene, activePopup == FishGuide::Popup::Pomodoro,
                        pressedBtn == FishGuide::PressedBtn::Clock);
    }
    const auto bannerX = [&](int bw) {
        if (activePopup == FishGuide::Popup::Volume) return std::max(4, std::min(210 - bw, (W - bw) / 2));
        if (activePopup == FishGuide::Popup::Brightness) return std::max(46, std::min(W - bw - 4, (W - bw) / 2));
        return std::max(4, (W - bw) / 2);
    };
    const int bannerY = (scene.pureView() == PureViewMode::BigClock && !showHud) ? 10 : 39;
    const bool hideForPomo = (activePopup == FishGuide::Popup::Pomodoro);
    if (scene.isAlarmRinging() || (power && power->shutdownHold > 0.01f) || (!hideForPomo && !scene.isNightlightMode())) [&]() __attribute__((noinline)) {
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
    } else if (!hideForPomo && !scene.isNightlightMode()) {
        // v21.0 Quiet-Luxury Frosted Glass Micro-Pill Toast: 19px translucent glass capsule + 1px hairline sheen + 2px jewel dot!
        const bool darkGlass = scene.isQuiet() || scene.daylightLevel() < 0.45f;
        const auto drawFrostedPill = [&](int bx, int by, int bw, int bh, uint16_t fillCol, uint16_t rimCol,
                                         unsigned fillA, unsigned rimA) {
            const int r = bh / 2;
            for (int dy = 0; dy < bh; ++dy) {
                const int yy = by + dy;
                if (yy < 0 || yy >= H) continue;
                int inset = 0;
                if (dy < r) {
                    const int d = r - dy;
                    inset = r - int(sqrtf(float(r * r - d * d)) + 0.5f);
                } else if (dy >= bh - r) {
                    const int d = dy - (bh - 1 - r);
                    inset = r - int(sqrtf(float(r * r - d * d)) + 0.5f);
                }
                const int x0 = std::max(0, bx + inset);
                const int x1 = std::min(W - 1, bx + bw - 1 - inset);
                if (x0 > x1) continue;
                uint16_t *row = pixels + yy * W;
                if (dy == 0 || dy == bh - 1) {
                    blendSpanFast(row, x0, x1, packRgb565(rimCol) * rimA + 0x01004008u, 16u - rimA);
                } else {
                    blendPixel(row[x0], rimCol, rimA);
                    if (x1 > x0) blendPixel(row[x1], rimCol, rimA);
                    if (x1 - 1 >= x0 + 1) {
                        const unsigned a = (dy == 1) ? std::min(15u, fillA + 2u) : fillA;
                        const uint16_t rowCol = (dy == 1) ? (darkGlass ? rgb(72, 114, 144) : rgb(255, 255, 252)) : fillCol;
                        blendSpanFast(row, x0 + 1, x1 - 1, packRgb565(rowCol) * a + 0x01004008u, 16u - a);
                    }
                }
            }
        };
        const auto drawToast = [&](const guide_text::Label &lbl, uint16_t dotCol, const char *extraAscii = nullptr,
                                   bool urgent = false) {
            const int extraW = (extraAscii && extraAscii[0]) ? (asciiTextWidth(extraAscii, 1) + 6) : 0;
            const int bh = 19;
            const int bw = std::min(W - 16, int(lbl.w) + extraW + 22);
            const int bx = bannerX(bw);
            const int by = bannerY;
            const uint16_t bgCol = urgent ? (darkGlass ? rgb(78, 26, 32) : rgb(255, 232, 228))
                                 : (darkGlass ? rgb(18, 32, 50) : rgb(252, 251, 246));
            const uint16_t rimCol = urgent ? rgb(224, 96, 86)
                                  : (darkGlass ? rgb(146, 206, 226) : rgb(134, 182, 194));
            const uint16_t txtCol = urgent ? (darkGlass ? rgb(255, 214, 206) : rgb(176, 44, 44))
                                  : (darkGlass ? rgb(238, 248, 254) : rgb(39, 52, 74));
            const uint16_t subCol = darkGlass ? rgb(170, 220, 236) : rgb(58, 120, 134);
            drawFrostedPill(bx, by, bw, bh, bgCol, rimCol, darkGlass ? 11u : 12u, darkGlass ? 6u : 7u);
            ellipse(pixels, bx + 9, by + bh / 2, 2, 2, dotCol);
            if (bx + 8 >= 0 && bx + 8 < W && by + bh / 2 - 1 >= 0 && by + bh / 2 - 1 < H) {
                pixels[(by + bh / 2 - 1) * W + bx + 8] = rgb(255, 254, 244);
            }
            drawLabel(pixels, bx + 16, by + (bh - int(lbl.h)) / 2, lbl, txtCol);
            if (extraAscii && extraAscii[0] && bx + 20 + int(lbl.w) + extraW - 6 <= bx + bw) {
                drawAsciiText(pixels, bx + 20 + int(lbl.w), by + (bh - 7) / 2, extraAscii, subCol, 1);
            }
        };
        const uint16_t dotGold  = rgb(244, 186, 68);
        const uint16_t dotMint  = rgb(88, 204, 158);
        const uint16_t dotCoral = rgb(242, 122, 108);
        const uint16_t dotSky   = rgb(96, 186, 228);

        if (power && !power->usbPowered && power->batteryPresent && power->percent >= 0 &&
            (power->criticalBattery || power->percent <= 6)) {
            // v43.2 Warm storybook bedtime farewell right before critical-battery auto-shutdown!
            drawToast(guide_text::critBatSleep, rgb(232, 84, 78), nullptr, true);
        } else if (power && !power->usbPowered && power->batteryPresent && power->percent >= 0 && power->percent <= 12 &&
            fmodf(scene.time, 18.0f) < 6.0f) {
            drawToast(guide_text::critBatWarn, rgb(232, 68, 68), nullptr, true);
        } else if (power && power->lowBattery && fmodf(scene.time, 36.0f) < 4.5f) {
            drawToast(guide_text::lowBatWarn, rgb(232, 104, 88), nullptr, true);
        } else if (scene.cacheClearedBannerActive()) {
            drawToast(guide_text::bannerCacheCleared, dotMint);
        } else if (scene.randomizeBannerActive()) {
            drawToast(guide_text::bannerRandomTank, dotGold);
        } else if (scene.dailyGoalBannerActive()) {
            drawToast(guide_text::dailyGoalDoneBanner, dotGold);
        } else if (scene.badgeBannerActive()) {
            drawToast(guide_text::badgeUnlockBanner, dotGold);
        } else if (scene.alarmWakeBannerActive()) {
            drawToast(guide_text::bannerAlarmWake, dotGold);
        } else if (scene.hideSeekBannerActive()) {
            const uint8_t hk = scene.hideSeekBannerKind();
            const auto &hLbl = hk == 0 ? guide_text::bannerHideStart
                             : hk == 1 ? guide_text::bannerHideFound
                             : hk == 2 ? guide_text::bannerHideWin : guide_text::bannerHideOver;
            drawToast(hLbl, hk == 2 ? dotGold : dotMint);
        } else if (scene.hideSeekActive()) {
            char hsTxt[20];
            snprintf(hsTxt, sizeof(hsTxt), "%u/%u %us", unsigned(scene.hideSeekFoundCount()),
                     unsigned(scene.hideSeekTotalCount()), unsigned(ceilf(scene.hideSeekRemainingSec())));
            drawToast(guide_text::lblHideSeek, dotGold, hsTxt);
        } else if (scene.usbBannerActive()) {
            if (scene.usbBannerIsCharging()) {
                drawToast(guide_text::bannerUsbCharge, dotMint);
            } else {
                char estTxt[12];
                const uint16_t em = scene.usbBannerEstMinutes();
                if (em >= 60) snprintf(estTxt, sizeof(estTxt), "~%u.%uh", unsigned(em / 60), unsigned((em % 60) / 6));
                else if (em > 0) snprintf(estTxt, sizeof(estTxt), "~%um", unsigned(em));
                else snprintf(estTxt, sizeof(estTxt), "...");
                drawToast(guide_text::bannerBatUnplug, dotGold, estTxt);
            }
        } else if (scene.pcNoticeBannerActive()) {
            drawToast(guide_text::bannerPcNotice, dotSky, scene.pcNoticeTag());
        } else if (scene.jukeBannerActive()) {
            const uint8_t jt = scene.jukeBannerTrack();
            const auto &jLbl = jt == 0 ? guide_text::jukeBanner0
                             : jt == 1 ? guide_text::jukeBanner1
                             : jt == 2 ? guide_text::jukeBanner2
                             : jt == 3 ? guide_text::jukeBannerCustom1
                             : jt == 4 ? guide_text::jukeBannerCustom2
                             : jt == 5 ? guide_text::jukeBannerCustom3 : guide_text::jukeBannerCustom;
            drawToast(jLbl, dotGold);
        } else if (scene.awayDiaryBannerActive()) {
            const uint8_t ak = scene.awayDiaryType();
            const auto &aLbl = ak == 1 ? guide_text::bannerAwayEgg
                             : ak == 2 ? guide_text::bannerAwayGrowth : guide_text::bannerAwayClean;
            drawToast(aLbl, dotGold);
        } else if (scene.ecoBannerActive() &&
                   (scene.ecoBannerType() == 3 || scene.ecoBannerType() == 4 || scene.ecoBannerType() == 5 ||
                    scene.ecoBannerType() == 7 || scene.ecoBannerType() == 8 || scene.ecoBannerType() == 9 ||
                    scene.ecoBannerType() == 10 || scene.ecoBannerType() == 11)) {
            const uint8_t ek = scene.ecoBannerType();
            const auto &eLbl = ek == 11 ? guide_text::bannerFishGrew
                             : ek == 7  ? guide_text::bannerEcoBubbleNest
                             : ek == 8  ? guide_text::bannerEcoAnemoneEgg
                             : ek == 9  ? guide_text::bannerEcoCaveEgg
                             : ek == 10 ? guide_text::bannerEcoLiveBirth
                             : ek == 3  ? guide_text::bannerEcoEggLay
                             : ek == 4  ? guide_text::bannerEcoEggHatch : guide_text::bannerEcoFryGrad;
            const uint16_t eDot = (ek == 4 || ek == 10 || ek == 11) ? dotGold : (ek == 7 ? dotSky : dotCoral);
            drawToast(eLbl, eDot);
        } else if (scene.snapSavedBannerActive()) {
            const auto notice = scene.polaroidTxNotice();
            if (notice == Scene::PolaroidTxNotice::SavedOk) {
                drawToast(guide_text::bannerSnapSaved, dotGold);
            } else if (notice == Scene::PolaroidTxNotice::StorageNotReady) {
                drawToast(guide_text::bannerStorageNeedInit, dotCoral);
            } else if (notice == Scene::PolaroidTxNotice::StorageRecovered) {
                drawToast(guide_text::bannerStorageReady, dotMint);
            } else if (notice == Scene::PolaroidTxNotice::SaveIndeterminate) {
                drawToast(guide_text::bannerSnapVerifying, dotGold);
            } else if (notice == Scene::PolaroidTxNotice::AlbumRecovering) {
                drawToast(guide_text::bannerAlbumRecovering, dotGold);
            } else if (notice == Scene::PolaroidTxNotice::DeletedOk) {
                drawToast(guide_text::bannerPhotoDeleted, dotMint);
            } else if (notice == Scene::PolaroidTxNotice::DeleteIndeterminate) {
                drawToast(guide_text::bannerDeleteUncertain, dotGold);
            } else if (notice == Scene::PolaroidTxNotice::SaveFailed) {
                drawToast(guide_text::bannerSnapSaveFail, dotCoral);
            } else {
                drawToast(guide_text::bannerDeleteFailed, dotCoral);
            }
        } else if (scene.breakDoneBannerActive()) {
            drawToast(guide_text::bannerBreakDone, dotMint);
        } else if (scene.focusRewardBannerActive()) {
            drawToast(guide_text::bannerFocusReward, dotGold);
        } else if (scene.dailyFortuneBannerActive()) {
            static const guide_text::Label *const fortunes[8] = {
                &guide_text::fortune0, &guide_text::fortune1, &guide_text::fortune2, &guide_text::fortune3,
                &guide_text::fortune4, &guide_text::fortune5, &guide_text::fortune6, &guide_text::fortune7,
            };
            drawToast(*fortunes[scene.dailyFortuneIndex() % 8u], dotCoral);
        } else if (scene.studioSyncedBannerActive()) {
            drawToast(guide_text::studioSyncedBanner, dotMint);
        } else if (scene.backupRestoredBannerActive()) {
            drawToast(guide_text::backupRestoredBanner, dotGold);
        } else if (scene.starWishBannerActive()) {
            drawToast(guide_text::starWishBanner, dotGold);
        } else if (scene.luckyPearlBannerActive()) {
            const auto &pLbl = scene.luckyPearlKind() == 0 ? guide_text::pearlFortune0
                             : scene.luckyPearlKind() == 1 ? guide_text::pearlFortune1
                             : scene.luckyPearlKind() == 2 ? guide_text::pearlFortune2 : guide_text::pearlFortune3;
            drawToast(pLbl, dotCoral);
        } else if (scene.hydrateDoneBannerActive()) {
            drawToast(guide_text::hydrateDone, dotSky);
        } else if (scene.shortTimerDoneBannerActive()) {
            drawToast(guide_text::shortTimerDone, dotGold);
        } else if (scene.pomodoroDoneBannerActive()) {
            drawToast(guide_text::pomoDone, dotGold);
        } else if (scene.discoveryBannerActive()) {
            drawToast(guide_text::badgeNew, dotGold);
        } else if (scene.activeSyncBanner() != SyncBanner::None) {
            const auto sb = scene.activeSyncBanner();
            const auto &lbl = sb == SyncBanner::SyncOk ? guide_text::syncOkBanner
                            : sb == SyncBanner::NeedWifi ? guide_text::syncNeedWifi : guide_text::syncFailBanner;
            drawToast(lbl, sb == SyncBanner::SyncOk ? dotMint : dotCoral);
        } else if (scene.greetingBannerActive()) {
            const uint8_t gk = scene.greetingKind();
            const auto &gLbl = gk == 0 ? guide_text::greetMorning
                             : gk == 1 ? guide_text::greetNoon
                             : gk == 2 ? guide_text::greetEvening
                             : gk == 3 ? guide_text::greetNight
                             : gk == 4 ? guide_text::greetReunion
                             : gk == 5 ? guide_text::greetCold
                             : gk == 6 ? guide_text::greetRain
                             : gk == 7 ? guide_text::greetXmas
                             : gk == 9 ? guide_text::greetUmbrella : guide_text::greetNewYear;
            drawToast(gLbl, (gk == 5 || gk == 6 || gk == 9) ? dotSky : dotGold);
        }
    }
    }();
}

// Compact ASCII-safe Wi-Fi SSID formatter for 5x7 status ribbons (handles UTF-8, trims spaces & respects pixel budgets cleanly!)
static void formatCompactSsid(const char *ssid, int maxChars, char *out, size_t outCap) {
    if (!out || outCap == 0) return;
    out[0] = '\0';
    if (!ssid || !ssid[0] || maxChars <= 0) return;
    auto isSupportedSsidAscii = [](unsigned char ch) {
        if ((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) return true;
        switch (ch) {
            case ' ': case '.': case ':': case '+': case '%': case '-': case '/':
            case '_': case '?': case '~': case '#': case '\'': case '&': case '!':
            case '(': case ')': case ',': case '@':
                return true;
            default:
                return false;
        }
    };
    char clean[40]{};
    int n = 0;
    for (int i = 0; ssid[i] && n < 38; ++i) {
        unsigned char ch = static_cast<unsigned char>(ssid[i]);
        if (ch == '*') ch = '-'; // Avoid colliding with drawAsciiChar's '*' -> degree symbol mapping!
        if (!isSupportedSsidAscii(ch)) continue;
        if (ch == ' ' && (n == 0 || clean[n - 1] == ' ')) continue; // Trim leading & collapse consecutive spaces!
        clean[n++] = static_cast<char>(ch);
    }
    while (n > 0 && clean[n - 1] == ' ') --n;
    clean[n] = '\0';
    if (n == 0) {
        snprintf(out, outCap, "WIFI");
        return;
    }
    const int capLim = std::min(maxChars, int(outCap) - 1);
    if (n <= capLim) {
        std::memcpy(out, clean, size_t(n) + 1u);
    } else if (capLim >= 4) {
        int keep = capLim - 2;
        while (keep > 1 && (clean[keep - 1] == ' ' || clean[keep - 1] == '_')) --keep;
        std::memcpy(out, clean, size_t(keep));
        out[keep] = '.';
        out[keep + 1] = '.';
        out[keep + 2] = '\0';
    } else {
        std::memcpy(out, clean, size_t(capLim));
        out[capLim] = '\0';
    }
}

void drawSettingsMenu(uint16_t *p, const Scene &scene, const PowerStatus &power,
                      uint8_t tab, int editClockMin,
                      uint8_t clearConfirmStage, float clearConfirmFrac,
                      float shutdownHold, uint8_t wakePolicy,
                      bool storageFault, uint8_t storageRepairStage,
                      float storageRepairFrac) {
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
    span(p, 0, 0, W, rgb(98, 168, 186));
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
        if (active) span(p, 8, tx + 6, tx + tw - 6, rgb(255, 254, 246));
        drawLabel(p, tx + (tw - lbl.w) / 2, 7 + (21 - lbl.h) / 2, lbl, active ? ink : cream);
    };
    drawTab(56, 66, guide_text::tabBasic, tab == 0);
    drawTab(126, 66, guide_text::tabClock, tab == 1);
    drawTab(196, 74, guide_text::tabMore, tab == 2);
    roundedCard(p, 274, 5, 43, 25, 8, ink);
    roundedCard(p, 276, 7, 39, 21, 6, peach);
    park::label(p, 295, 9, "乐园", ink);

    const auto drawRow = [&](int y, const guide_text::Label &name, const guide_text::Label &val, uint16_t pillCol) {
        drawLabel(p, 22, y + 1, name, ink);
        roundedCard(p, 208, y, 88, 19, 7, ink);
        roundedCard(p, 210, y + 2, 84, 15, 5, pillCol);
        drawLabel(p, 210 + (84 - val.w) / 2, y + 2 + (15 - val.h) / 2, val, ink);
    };

    if (tab == 0) {
        // Card 1: Battery Voltage, Estimated Percentage & Power Source (with USB charging animation!)
        roundedCard(p, 10, 41, 300, 82, 12, ink);
        roundedCard(p, 12, 43, 296, 78, 10, aqua);
        span(p, 44, 22, 298, rgb(212, 246, 250));

        const int gx = 200, gy = 47, gw = 88, gh = 24;
        roundedCard(p, gx, gy, gw, gh, 6, ink);
        roundedCard(p, gx + gw - 1, gy + 6, 6, 12, 3, ink);
        roundedCard(p, gx + 3, gy + 3, gw - 6, gh - 6, 4, cream);
        const int pct = power.percent >= 0 ? int(power.percent) : 0;
        const bool charging = power.usbPowered && power.batteryPresent && pct < 99;
        const uint16_t barCol = power.lowBattery ? coral : pct <= 35 ? rgb(248, 200, 96) : rgb(116, 214, 162);
        if (power.batteryPresent && pct > 0) {
            const int fillW = std::max(6, (gw - 10) * pct / 100);
            roundedCard(p, gx + 5, gy + 5, fillW, gh - 10, 3, barCol);
            if (fillW >= 8) span(p, gy + 6, gx + 7, gx + 3 + fillW, rgb(220, 252, 232));
            if (charging && fillW >= 12) {
                const int waveX = gx + 5 + int(fmodf(scene.time * 42.0f, float(fillW - 6)));
                roundedCard(p, waveX, gy + 6, 6, gh - 12, 2, rgb(186, 248, 212));
            }
        }
        char pctText[12];
        if (power.batteryPresent && power.percent >= 0) snprintf(pctText, sizeof(pctText), "%d%%", pct);
        else snprintf(pctText, sizeof(pctText), "--%%");
        // Compact runtime / charging readout right beneath the battery gauge!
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
        drawAsciiText(p, 196 + std::max(0, (46 - rw) / 2), gy + 28, runText, power.lowBattery ? coral : tealSub, 1);
        // v43.9 (B05): Compact Wake Policy pill right next to runtime readout (x=246..304, y=71..84)
        const char *wkTxt = wakePolicy == 0 ? "WK:SEN" : (wakePolicy == 2 ? "WK:ECO" : "WK:BAL");
        const uint16_t wkCol = wakePolicy == 0 ? rgb(255, 224, 174)
                             : wakePolicy == 2 ? rgb(174, 236, 206) : rgb(210, 234, 250);
        roundedCard(p, 246, 71, 58, 14, 5, ink);
        roundedCard(p, 247, 72, 56, 12, 4, wkCol);
        drawAsciiText(p, 247 + (56 - asciiTextWidth(wkTxt, 1)) / 2, 75, wkTxt, ink, 1);

        // v25.1 Direct Touch Power Controls right beneath the battery gauge:
        // Left: Short-tap [息屏] (x=194..234, y=88..115) | Right: 1.8s Hold [长按关机] with live fill bar (x=238..304, y=88..115)!
        roundedCard(p, 194, 88, 40, 27, 7, ink);
        roundedCard(p, 196, 90, 36, 23, 5, rgb(196, 214, 248));
        drawLabel(p, 196 + (36 - int(guide_text::btnSleepScreen.w)) / 2,
                  90 + (23 - int(guide_text::btnSleepScreen.h)) / 2, guide_text::btnSleepScreen, ink);

        const float sh = clampf(shutdownHold, 0.0f, 1.0f);
        const uint16_t pwrBorder = sh > 0.01f ? rgb(192, 34, 42) : rgb(166, 52, 60);
        roundedCard(p, 238, 88, 66, 27, 7, pwrBorder);
        roundedCard(p, 240, 90, 62, 23, 5, rgb(252, 214, 210));
        const int fillEndX = sh > 0.01f ? (240 + std::max(6, int(62.0f * sh + 0.5f))) : 240;
        if (sh > 0.01f) {
            roundedCard(p, 240, 90, fillEndX - 240, 23, 5, sh > 0.85f ? rgb(216, 46, 52) : rgb(236, 78, 76));
        }
        {
            // Dynamic split-color mask: crisp cream on the filled crimson bar, rich ruby on the unfilled blush side!
            const auto &lbl = guide_text::btnHoldShutdown;
            const int lx0 = 240 + (62 - int(lbl.w)) / 2;
            const int ly0 = 90 + (23 - int(lbl.h)) / 2;
            const uint16_t rubyTxt = rgb(146, 30, 38);
            for (int row = 0; row < int(lbl.rows); ++row) {
                const int py = ly0 + int(lbl.yOff) + row;
                if (py < 0 || py >= H) continue;
                for (int col = 0; col < int(lbl.w); ++col) {
                    const int idx = row * int(lbl.w) + col;
                    if (lbl.bits[idx >> 3] & (128 >> (idx & 7))) {
                        const int px = lx0 + col;
                        if (px >= 0 && px < W) p[py * W + px] = (px < fillEndX) ? cream : rubyTxt;
                    }
                }
            }
        }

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
            const int ex = 96 + int(srcLbl.w) + 4;
            const int ew = int(guide_text::ecoSaveBadge.w) + 8;
            if (ex + ew < 192) {
                roundedCard(p, ex, 98, ew, 17, 6, ink);
                roundedCard(p, ex + 1, 99, ew - 2, 15, 5, mint);
                drawLabel(p, ex + 4, 99 + (15 - int(guide_text::ecoSaveBadge.h)) / 2, guide_text::ecoSaveBadge, ink);
            }
        }

        // Card 2 (Tab 0 鱼缸声画): 背景+套装 / 背景声景 / 纯净观赏 / 安静模式!
        roundedCard(p, 10, 126, 300, 93, 12, ink);
        roundedCard(p, 12, 128, 296, 89, 10, cream);
        span(p, 129, 22, 298, rgb(255, 254, 246));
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
                           : am == AmbientMode::CrystalBowl ? guide_text::ambBowl
                           : am == AmbientMode::Jukebox ? guide_text::ambJuke : guide_text::optOff;
        const uint16_t ambCol = am == AmbientMode::Off ? rgb(228, 236, 236)
                              : am == AmbientMode::OceanFlow ? rgb(174, 228, 238)
                              : am == AmbientMode::RainNight ? rgb(186, 210, 246)
                              : am == AmbientMode::CrystalBowl ? rgb(214, 222, 255)
                              : am == AmbientMode::Jukebox ? rgb(255, 234, 172) : rgb(255, 224, 178);
        if (am == AmbientMode::Jukebox) {
            drawLabel(p, 22, 152, guide_text::lblAmbient, ink);
            roundedCard(p, 169, 151, 80, 19, 7, ink);
            roundedCard(p, 171, 153, 76, 15, 5, ambCol);
            drawLabel(p, 171 + (76 - int(ambLbl.w)) / 2, 153 + (15 - int(ambLbl.h)) / 2, ambLbl, ink);
            roundedCard(p, 253, 151, 43, 19, 7, ink);
            roundedCard(p, 255, 153, 39, 15, 5, mint);
            drawLabel(p, 255 + (39 - int(guide_text::btnNextTrack.w)) / 2,
                      153 + (15 - int(guide_text::btnNextTrack.h)) / 2, guide_text::btnNextTrack, ink);
        } else {
            drawRow(152, guide_text::lblAmbient, ambLbl, ambCol);
        }
        const auto pv = scene.pureView();
        const auto &pvLbl = pv == PureViewMode::ClockOnly ? guide_text::pvClock
                          : pv == PureViewMode::BigClock ? guide_text::pvBigClock
                          : pv == PureViewMode::FullClean ? guide_text::pvFull
                          : pv == PureViewMode::Nightlight ? guide_text::pvNightlight : guide_text::pvOff;
        const uint16_t pvCol = pv == PureViewMode::Off ? rgb(228, 236, 236)
                             : pv == PureViewMode::ClockOnly ? mint
                             : pv == PureViewMode::BigClock ? rgb(174, 228, 244)
                             : pv == PureViewMode::Nightlight ? rgb(224, 212, 248) : peach;
        const auto cs = scene.bigClockStyle();
        const auto &csLbl = cs == BigClockStyle::FlipClock ? guide_text::clockFlip
                          : cs == BigClockStyle::MinimalAmber ? guide_text::clockMinimal
                          : cs == BigClockStyle::AnalogDial ? guide_text::clockAnalog : guide_text::clockClassic;
        const uint16_t csCol = cs == BigClockStyle::FlipClock ? rgb(255, 238, 192)
                             : cs == BigClockStyle::MinimalAmber ? rgb(252, 212, 168)
                             : cs == BigClockStyle::AnalogDial ? rgb(206, 246, 228) : rgb(198, 238, 246);
        drawLabel(p, 22, 174, guide_text::lblClockStyle, ink);
        roundedCard(p, 52, 173, 86, 19, 7, ink);
        roundedCard(p, 54, 175, 82, 15, 5, csCol);
        drawLabel(p, 54 + (82 - int(csLbl.w)) / 2, 175 + (15 - int(csLbl.h)) / 2, csLbl, ink);
        drawLabel(p, 148, 174, guide_text::lblPureView, ink);
        roundedCard(p, 208, 173, 88, 19, 7, ink);
        roundedCard(p, 210, 175, 84, 15, 5, pvCol);
        drawLabel(p, 210 + (84 - int(pvLbl.w)) / 2, 175 + (15 - int(pvLbl.h)) / 2, pvLbl, ink);
        drawLabel(p, 22, 195, guide_text::lblQuietShort, ink);
        const auto &qLbl = scene.isQuiet() ? guide_text::optOn : guide_text::optOff;
        const uint16_t qCol = scene.isQuiet() ? mint : rgb(228, 236, 236);
        roundedCard(p, 54, 194, 96, 19, 7, ink);
        roundedCard(p, 56, 196, 92, 15, 5, qCol);
        drawLabel(p, 56 + (92 - int(qLbl.w)) / 2, 196 + (15 - int(qLbl.h)) / 2, qLbl, ink);
        const auto wxm = scene.weatherOverride();
        const auto &wxLbl = wxm == WeatherOverride::Clear ? guide_text::wClear
                          : wxm == WeatherOverride::Rain  ? guide_text::wRain
                          : wxm == WeatherOverride::Snow  ? guide_text::wSnow
                          : wxm == WeatherOverride::Windy ? guide_text::wWindy : guide_text::optAuto;
        const uint16_t wxCol = wxm == WeatherOverride::Clear ? rgb(255, 236, 168)
                             : wxm == WeatherOverride::Rain  ? rgb(184, 212, 248)
                             : wxm == WeatherOverride::Snow  ? rgb(206, 242, 255)
                             : wxm == WeatherOverride::Windy ? rgb(188, 242, 224) : rgb(218, 240, 246);
        drawLabel(p, 162, 195, guide_text::lblWeatherShort, ink);
        roundedCard(p, 194, 194, 102, 19, 7, ink);
        roundedCard(p, 196, 196, 98, 15, 5, wxCol);
        drawLabel(p, 196 + (98 - int(wxLbl.w)) / 2, 196 + (15 - int(wxLbl.h)) / 2, wxLbl, ink);
    } else if (tab == 1) {
        // Tab 1 (时间电源): Clock Calibration Card + Time/Sleep/Mist Settings!
        roundedCard(p, 10, 41, 300, 82, 12, ink);
        roundedCard(p, 12, 43, 296, 78, 10, aqua);
        span(p, 44, 22, 298, rgb(212, 246, 250));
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
        // v38.1 Compact live Wi-Fi / last time-sync / temperature status ribbon right inside Clock Card!
        {
            int rightLimit = 296;
            if (scene.hasRealTemp()) {
                char tmpLine[18];
                if (scene.hasDailyTempRange()) {
                    snprintf(tmpLine, sizeof(tmpLine), "%d* %d~%d*", int(scene.realTemperatureC()),
                             int(scene.dailyTempMinC()), int(scene.dailyTempMaxC()));
                } else {
                    snprintf(tmpLine, sizeof(tmpLine), "%d*C", int(scene.realTemperatureC()));
                }
                const int tw = asciiTextWidth(tmpLine, 1);
                drawAsciiText(p, 296 - tw, 76, tmpLine, tealSub, 1);
                rightLimit = 296 - tw - 8;
            }
            const char *ssid = scene.networkSsid();
            char netLine[36];
            if (ssid && ssid[0]) {
                const int availChars = std::max(11, (rightLimit - 24) / 6);
                const int maxSsid = std::max(5, std::min(18, availChars - 11)); // 5 ("WIFI:") + 6 (" HH:MM")
                char shortSsid[20]{};
                formatCompactSsid(ssid, maxSsid, shortSsid, sizeof(shortSsid));
                const int sm = scene.lastSyncMinutes();
                if (sm >= 0) snprintf(netLine, sizeof(netLine), "WIFI:%s %02d:%02d", shortSsid, (sm / 60) % 24, sm % 60);
                else snprintf(netLine, sizeof(netLine), "WIFI:%s --:--", shortSsid);
            } else {
                snprintf(netLine, sizeof(netLine), "NO WIFI");
            }
            drawAsciiText(p, 24, 76, netLine, (ssid && ssid[0] && scene.lastSyncMinutes() >= 0) ? tealSub : rgb(104, 146, 158), 1);
        }
        // 4 generous tactile - / + buttons for Hours & Minutes!
        const auto drawStepBtn = [&](int bx, const char *sym, uint16_t fillCol) {
            roundedCard(p, bx, 86, 50, 26, 8, ink);
            roundedCard(p, bx + 2, 88, 46, 22, 6, fillCol);
            drawAsciiText(p, bx + 20, 92, sym, ink, 2);
        };
        drawStepBtn(26, "-", cream);
        drawStepBtn(84, "+", cream);
        drawStepBtn(180, "-", cream);
        drawStepBtn(238, "+", cream);
        drawAsciiText(p, 152, 95, ":", tealSub, 2);

        // Card 2 (4 crisp 2-column symmetric rows):
        // Row 0: 护眼调光 + 昼夜跟随 | Row 1: 整点报时 + 气泡时钟
        // Row 2: 日出闹钟 + 自动息屏 | Row 3: 玻璃水雾 + 喝水提醒
        roundedCard(p, 10, 126, 300, 93, 12, ink);
        roundedCard(p, 12, 128, 296, 89, 10, cream);
        span(p, 129, 22, 298, rgb(255, 254, 246));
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
        span(p, 44, 22, 298, rgb(212, 246, 250));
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

        // Card 2: When storage is unmounted/degraded, surface a friendly 2-step Chinese on-device repair card;
        // otherwise keep the normal 3-stage anti-misclick Soft Cache Reset card!
        if (storageFault) {
            const bool armed = storageRepairStage >= 1u;
            const uint16_t cardBorder = armed ? rgb(212, 72, 46) : rgb(214, 140, 38);
            const uint16_t cardBg = armed ? rgb(255, 236, 230) : rgb(255, 248, 224);
            roundedCard(p, 10, 131, 300, 88, 12, cardBorder);
            roundedCard(p, 12, 133, 296, 84, 10, cardBg);
            drawLabel(p, 22, 138, guide_text::moreStorageTitle, armed ? rgb(192, 44, 38) : ink);
            const int bw = int(guide_text::moreStorageBadge.w) + 12;
            roundedCard(p, 300 - bw, 138, bw, 17, 6, cardBorder);
            roundedCard(p, 301 - bw, 139, bw - 2, 15, 5, armed ? rgb(255, 214, 204) : rgb(255, 234, 174));
            drawLabel(p, 300 - bw + 6, 139 + (15 - int(guide_text::moreStorageBadge.h)) / 2,
                      guide_text::moreStorageBadge, armed ? rgb(186, 40, 36) : rgb(148, 86, 16));

            const auto &subLbl = armed ? guide_text::moreStorageSub1 : guide_text::moreStorageSub0;
            drawLabel(p, 22, 159, subLbl, armed ? rgb(186, 46, 38) : tealSub);

            const auto &btnLbl = armed ? guide_text::btnRepairStorage1 : guide_text::btnRepairStorage0;
            const uint16_t btnFill = armed ? rgb(255, 198, 132) : mint;
            roundedCard(p, 22, 179, 276, 31, 9, cardBorder);
            roundedCard(p, 24, 181, 272, 27, 7, btnFill);
            drawLabel(p, 24 + (272 - int(btnLbl.w)) / 2,
                      181 + (24 - int(btnLbl.h)) / 2, btnLbl, ink);
            if (armed && storageRepairFrac > 0.01f) {
                const int barW = std::max(6, int(252.0f * clampf(storageRepairFrac, 0.0f, 1.0f) + 0.5f));
                rect(p, 34, 204, 252, 2, rgb(216, 168, 92));
                rect(p, 34, 204, barW, 2, rgb(208, 72, 62));
            }
        } else {
            const bool armed1 = clearConfirmStage == 1;
            const bool armed2 = clearConfirmStage >= 2;
            const uint16_t cardBorder = armed2 ? rgb(212, 46, 46) : armed1 ? rgb(218, 132, 34) : ink;
            const uint16_t cardBg = armed2 ? rgb(255, 232, 230) : armed1 ? rgb(255, 244, 220) : cream;
            roundedCard(p, 10, 131, 300, 88, 12, cardBorder);
            roundedCard(p, 12, 133, 296, 84, 10, cardBg);
            if (!armed1 && !armed2) span(p, 134, 22, 298, rgb(255, 254, 246));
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
    }

    // Bottom cozy hint.
    drawLabel(p, (W - guide_text::settingsHint.w) / 2, 222, guide_text::settingsHint, tealSub);
}

void drawPowerHoldOverlay(uint16_t *pixels, float shutdownHold) {
    if (!pixels || shutdownHold <= 0.01f) return;
    const int bw = 132, bh = 30;
    const int bx = (W - bw) / 2, by = 6;
    roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
    roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 248, 224));
    drawLabel(pixels, bx + (bw - int(guide_text::holdShutdown.w)) / 2, by + 2,
              guide_text::holdShutdown, rgb(39, 47, 78));
    roundedCard(pixels, bx + 10, by + 20, bw - 20, 6, 3, rgb(218, 232, 232));
    const int fill = std::max(4, int((bw - 20) * clampf(shutdownHold, 0.0f, 1.0f)));
    roundedCard(pixels, bx + 10, by + 20, fill, 6, 3, rgb(242, 132, 118));
}

uint8_t pickShutdownSpecies(const Scene *scene, uint32_t seed) {
    if (!scene || scene->fishCount() == 0u) return 13u; // Fallback: Coral Puffer
    uint8_t pool[N * 4]{};
    unsigned count = 0u;
    const unsigned n = std::min<unsigned>(scene->fishCount(), unsigned(N));
    for (unsigned i = 0; i < n; ++i) {
        const uint8_t sp = scene->fish[i].species;
        if (sp >= TotalSpeciesCount) continue;
        unsigned weight = 1u;
        if (scene->isPinned(sp)) weight += 1u;
        if (scene->affectionStars(sp) >= 3u) weight += 1u;
        for (unsigned w = 0; w < weight && count < sizeof(pool); ++w) {
            pool[count++] = sp;
        }
    }
    if (count == 0u) return 13u;
    const uint32_t mix = seed * 2654435761u ^ (seed >> 16);
    return pool[mix % count];
}

void drawShutdownAnimation(uint16_t *p, float progress, float time, const Scene *scene, int8_t overrideSpecies) {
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
    ellipse(p, 72, 68, 13, 13, moonCol);
    ellipse(p, 79, 63, 10, 10, cardBg);

    // Dynamic sleepy hero from the user's actual tank (wears its real 3-star hat & snoozes in HD 3D!)
    const uint8_t sp = (overrideSpecies >= 0 && overrideSpecies < int(TotalSpeciesCount))
        ? uint8_t(overrideSpecies)
        : pickShutdownSpecies(scene, scene ? (scene->meals * 31u + scene->companionDays * 7u + scene->fishCount()) : 0u);
    const float sleepScale = (sp == 20) ? 1.16f
                           : (sp == 17) ? 1.28f
                           : (sp == 2 || sp == 19) ? 1.30f
                           : (sp == 8 || sp == 14 || sp == 15 || sp == 16 || sp == 21) ? 1.32f
                           : (sp == 10 || sp == 11) ? 1.34f
                           : 1.48f;
    const int sleepBaseY = (sp == 14 || sp == 16) ? 88 : (sp == 20 ? 91 : 90);

    uint8_t rMap[32], gMap[64], bMap[32];
    for (int i = 0; i < 32; ++i) { rMap[i] = uint8_t(i * fade + .5f); bMap[i] = uint8_t(i * fade + .5f); }
    for (int i = 0; i < 64; ++i) gMap[i] = uint8_t(i * fade + .5f);
    FishLighting sleepLit{};
    sleepLit.enabled = true;
    sleepLit.hdShowcase = true;
    sleepLit.depthZ = 0.90f;
    sleepLit.rayLit = 0.25f * fade;
    sleepLit.nightAmt = 0.55f;
    sleepLit.causticPhase = time * 0.6f;
    sleepLit.lightDirX = -0.35f;
    sleepLit.rimCol = tint(238, 246, 255);
    sleepLit.shadeCol = tint(44, 62, 104);
    sleepLit.fogCol = cardBg;
    sleepLit.sandBounce = 0.22f * fade;
    sleepLit.sandBounceCol = tint(164, 188, 228);
    sleepLit.sssCol = tint(255, 212, 198);
    sleepLit.inkRimCol = tint(94, 120, 168);
    sleepLit.fadeGain = fade;
    const int bob = int(sinf(time * 2.5f) * 2.5f);
    const float sleepYaw = fastSin(time * 0.85f) * 0.22f;
    const float sleepCos = fastCos(sleepYaw);
    int hatX = W / 2, hatY = sleepBaseY - 14;
    bool hatBehind = false;
    drawFish(p, sp, W / 2, sleepBaseY + bob, 1, sleepScale, time * 1.15f, false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             rMap, gMap, bMap, nullptr, 0, 0, FishQuirk::None, false,
             sleepCos, EyeExpr::Sleepy, 0, 0, 0.0f, false, 0.14f,
             0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, time * 1.0f, 1.0f, 0.0f,
             false, 0.0f, 0.0f, 0.0f, true, 0.0f, &sleepLit, 0.0f, 1, sleepYaw,
             &hatX, &hatY, &hatBehind);
    if (scene && scene->affectionStars(sp) >= 3u && !hatBehind) {
        const uint8_t hStyle = scene->speciesHat(sp);
        if (hStyle != 4u) {
            const bool isXmas = scene->currentHoliday() == HolidayKind::Christmas;
            const unsigned hAlpha = static_cast<unsigned>(clampf(16.0f * fade + 0.5f, 0.0f, 16.0f));
            const float hSc = clampf(sleepScale * (sp == 20 ? 1.04f : 0.86f), 0.90f, 1.24f);
            drawFishHat(p, hatX, std::max(44, hatY), hStyle, isXmas, false, hAlpha,
                        rMap, gMap, bMap, cardBg, 0u, 0.0f, sleepCos, hSc, 0.35f);
        }
    }

    // Floating dreamy z Z above the sleeping companion.
    for (int z = 0; z < 2; ++z) {
        const float cyc = fmodf(progress * 1.4f + z * 0.45f, 1.0f);
        const int zx = W / 2 + 26 + z * 14 + int(sinf(cyc * 6.28f) * 3.0f);
        const int zy = 76 - int(cyc * 24.0f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - cyc) * 16.0f * fade, 0.0f, 16.0f));
        drawSleepZ(p, zx, zy, z == 1, a, 0.3f);
    }

    // Tiny cozy companion nickname pill (or golden affection stars) tucked cleanly in upper-right of sleep card!
    if (scene && sp < TotalSpeciesCount) {
        const auto *nick = scene->fishNicknameForSpecies(sp);
        const uint16_t tagBg = tint(34, 56, 94);
        const uint16_t tagFg = tint(255, 240, 186);
        if (nick && nick->active && (nick->width > 0 || nick->asciiFallback[0])) {
            const int tw = nick->width > 0 ? int(nick->width) : asciiTextWidth(nick->asciiFallback, 1);
            const int pw = std::min(92, tw + 10);
            const int px = 272 - pw;
            roundedCard(p, px, 44, pw, 15, 6, tagBg);
            if (nick->width > 0) {
                const int bw = int(nick->width), bh = int(nick->height);
                const int ox = px + (pw - bw) / 2, oy = 44 + (15 - bh) / 2;
                for (int r = 0; r < bh; ++r) {
                    const int sy = oy + r;
                    if (sy < 0 || sy >= H) continue;
                    for (int c = 0; c < bw; ++c) {
                        const int bit = r * bw + c;
                        if (nick->bits[bit >> 3] & (0x80u >> (bit & 7))) {
                            const int sx = ox + c;
                            if (sx >= 0 && sx < W) p[sy * W + sx] = tagFg;
                        }
                    }
                }
            } else {
                drawAsciiText(p, px + (pw - tw) / 2, 48, nick->asciiFallback, tagFg, 1);
            }
        } else {
            const uint8_t stars = scene->affectionStars(sp);
            if (stars > 0u) {
                const int pw = int(stars) * 11 + 10;
                const int px = 272 - pw;
                roundedCard(p, px, 45, pw, 15, 6, tagBg);
                for (unsigned si = 0; si < stars; ++si) {
                    const int sx = px + 10 + int(si) * 11;
                    const int sy = 52;
                    rect(p, sx - 2, sy, 5, 1, moonCol);
                    rect(p, sx, sy - 2, 1, 5, moonCol);
                    p[(sy - 1) * W + (sx - 1)] = tagFg;
                    p[(sy - 1) * W + (sx + 1)] = tagFg;
                    p[(sy + 1) * W + (sx - 1)] = tagFg;
                    p[(sy + 1) * W + (sx + 1)] = tagFg;
                }
            }
        }
    }

    drawLabel(p, (W - guide_text::goodnightTitle.w) / 2, scene ? 124 : 132, guide_text::goodnightTitle, cream);
    drawLabel(p, (W - guide_text::goodnightSub.w) / 2, scene ? 154 : 166, guide_text::goodnightSub, mint);
    // v12.0/v20.0 Warm Goodnight Daily Companion Recap pill (highlights today's focus when logged!)
    if (scene) {
        char recap[60];
        const uint16_t todayFocusM = scene->focusWeekDayMinutes(6);
        if (todayFocusM > 0) {
            snprintf(recap, sizeof(recap), "DAY %u  %lu MEALS  TODAY +%uM",
                     unsigned(scene->companionDays), (unsigned long)scene->meals, unsigned(todayFocusM));
        } else {
            snprintf(recap, sizeof(recap), "DAY %u  %lu MEALS  %luM FOCUS",
                     unsigned(scene->companionDays), (unsigned long)scene->meals,
                     (unsigned long)scene->totalFocusMinutes);
        }
        const int rw = asciiTextWidth(recap, 1);
        const int rx = (W - rw) / 2;
        roundedCard(p, rx - 8, 180, rw + 16, 15, 6, tint(34, 56, 94));
        drawAsciiText(p, rx, 184, recap, tint(255, 234, 168), 1);
    }
}

static void drawGuideCard(uint16_t *p, unsigned page, float time, int x,
                          const Scene *scene, float previewReact,
                          float previewYaw = 0.0f, float previewPitch = 0.0f, bool previewSpinning = false) {
    const auto *card = guide_text::cards[page];
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t aquaBg = rgb(174, 228, 238);
    const uint16_t paper = rgb(255, 250, 236);
    const uint16_t tealSub = rgb(44, 112, 128);
    const bool inTank = scene && scene->isInTank(page);
    const uint8_t stars = scene ? scene->affectionStars(page) : 0;

    // Thick dark-navy crayon framed aqua showcase card (spacious y=38..136 for clearly labeled rows!).
    roundedCard(p, x + 10, 38, 300, 98, 12, ink);
    roundedCard(p, x + 12, 40, 296, 94, 10, aquaBg);
    const int stageCx = x + 236;
    const int cardMinX = std::max(0, x + 14);
    const int cardMaxX = std::min(W - 1, x + 305);
    // v36.0 Contrast-Adaptive Lagoon-Teal 3D Aquatic Diorama Dome (richer teal behind pale/pastel species so every silhouette pops!)
    const bool paleSpecies = (page == 2 || page == 4 || page == 8 || page == 14 ||
                              page == 15 || page == 19 || page == 20 || page == 21);
    const uint16_t domeRimCol  = paleSpecies ? rgb(88, 162, 192)  : rgb(112, 186, 208);
    const uint16_t domeMidCol  = paleSpecies ? rgb(134, 204, 224) : rgb(166, 224, 236);
    const uint16_t domeCoreCol = paleSpecies ? rgb(176, 228, 240) : rgb(208, 242, 248);
    blendEllipse(p, stageCx, 87, 60, 39, domeRimCol, paleSpecies ? 13u : 12u);
    drawRadialWatercolorGlow(p, stageCx - 5, 82, 56, 36, domeMidCol, 13.5f);
    drawRadialWatercolorGlow(p, stageCx - 8, 76, 30, 21, domeCoreCol, 7.2f);
    {
        const uint32_t beamPack = packRgb565(rgb(246, 255, 253));
        static constexpr int bBase[2] = {-24, 10};
        for (int b = 0; b < 2; ++b) {
            for (int sy = 48; sy <= 122; sy += 2) {
                const float frac = float(sy - 48) * (1.0f / 74.0f);
                // Clip cleanly inside the 60x39 studio water dome so shafts never spill into card text!
                const float dyN = (float(sy) - 87.0f) * (1.0f / 38.0f);
                if (dyN * dyN >= 0.96f) continue;
                const int domeHalfW = int(58.0f * sqrtf(std::max(0.0f, 1.0f - dyN * dyN)));
                const int domeMinX = std::max(cardMinX, stageCx - domeHalfW);
                const int domeMaxX = std::min(cardMaxX, stageCx + domeHalfW);
                const float env = (frac < 0.16f ? frac / 0.16f : 1.0f) * (1.0f - frac * 0.68f);
                const int cxB = stageCx + bBase[b] + int(frac * 20.0f + fastSin(time * 0.6f + float(b)) * 1.8f);
                const int hw = 7 + int(frac * 6.0f);
                const int x0 = std::max(domeMinX, cxB - hw);
                const int x1 = std::min(domeMaxX, cxB + hw);
                if (x0 < x1) {
                    const float fa = env * (b == 0 ? 3.8f : 2.6f);
                    blendSpanDither2D(p + sy * W, x0, x1, sy, beamPack, fa);
                    if (sy + 1 <= 123) blendSpanDither2D(p + (sy + 1) * W, x0, x1, sy + 1, beamPack, fa);
                }
            }
        }
    }
    for (int i = 0; i < 6; ++i) {
        const int bubbleX = x + 174 + i * 22;
        const int by = 124 - int(fmodf(time * 7 + i * 11, 68));
        drawBubble(p, bubbleX, by, 2 + (i % 2), 0.0f);
    }
    // v37.0 22/22 Full 3D Turntable Framing (calibrated headroom & centering across ALL 22 true-3D species!)
    float prevScale = 1.38f;
    int prevOffXBase = 0;
    int prevOffYBase = 2;
    switch (page) {
        case 2:  prevScale = 1.30f; prevOffXBase = 4;  prevOffYBase = 2; break; // Betta veil tail
        case 5:  prevScale = 1.32f; prevOffXBase = 6;  prevOffYBase = 1; break; // Guppy fan tail
        case 8:  prevScale = 1.24f; prevOffXBase = 0;  prevOffYBase = 3; break; // Angelfish tall sails
        case 9:  prevScale = 1.26f; prevOffXBase = 0;  prevOffYBase = 2; break; // Discus tall body
        case 10: prevScale = 1.24f; prevOffXBase = 0;  prevOffYBase = 2; break; // 3D Seahorse upright spire
        case 11: prevScale = 1.24f; prevOffXBase = 0;  prevOffYBase = 2; break; // Lionfish spines
        case 14: prevScale = 1.28f; prevOffXBase = 0;  prevOffYBase = 2; break; // 3D Starlight Jellyfish
        case 17: prevScale = 1.28f; prevOffXBase = -2; prevOffYBase = 2; break; // 3D Sea Turtle span
        case 19: prevScale = 1.32f; prevOffXBase = 2;  prevOffYBase = 2; break; // Tancho Koi
        case 20: prevScale = 1.18f; prevOffXBase = 0;  prevOffYBase = 2; break; // V1 3D Baby Beluga centered on turntable
        case 21: prevScale = 1.24f; prevOffXBase = 1;  prevOffYBase = 2; break; // 3D Ice Leafy Seadragon
        default: break;
    }

    // v37.0/v40.0 Dreamy idle breath/sway (+-14 deg visual-only) + ALL 22/22 distinct tap-to-trigger Species Signature 3D Tricks!
    const bool isFlourishSp = (page == 0 || page == 5 || page == 8 || page == 9 || page == 19);
    const float reactDur = isPuffer(page) ? 2.6f
                         : page == 20 ? 2.2f
                         : (page == 2 || page == 11 || page == 14 || page == 15 || page == 16 || page == 17 || page == 21) ? 2.0f
                         : (isFlourishSp || page == 10 || page == 18) ? 1.9f
                         : (page == 1 || page == 3 || page == 4 || page == 7) ? 1.8f : 1.6f;
    const bool reacting = previewReact > 0.01f;
    const float reactT = reacting ? clampf(1.0f - previewReact / reactDur, 0.0f, 1.0f) : 0.0f;
    float effYaw = previewYaw;
    if (!previewSpinning && fabsf(previewYaw) < 0.002f && !reacting) {
        effYaw = fastSin(time * 1.15f) * 0.24f; // Gentle +-13.8 deg living showcase sway (previewYaw stays 0 for tests!)
    }
    float effPitch = previewPitch;
    float puffPreview = 0.0f;
    float hopPreview = 0.0f;
    float eatOpenPrev = 0.0f;
    float swimEffortPrev = previewSpinning ? 0.62f : 0.48f;
    float rollTrickPrev = 0.0f;
    int trickDx = 0, trickDy = 0;
    bool blushPrev = false;
    EyeExpr eyePrev = EyeExpr::Normal;
    FishQuirk quirkPrev = FishQuirk::None;
    float phaseSpeed = 3.0f;

    if (reacting) {
        phaseSpeed = 6.4f;
        if (isPuffer(page)) {
            puffPreview = clampf(previewReact * 0.62f, 0.0f, 1.08f);
            effYaw += fastSin(reactT * 3.1415926f) * 0.96f; // Turns goofy puffed cheeks toward viewer!
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            eyePrev = (reactT < 0.35f) ? EyeExpr::Surprised : EyeExpr::Starry;
            rollTrickPrev = fastSin(reactT * 18.85f) * (page == 12 ? 0.14f : 0.09f) * (1.0f - reactT * 0.45f);
            blushPrev = true;
        } else if (page == 2) {
            // #2 Betta: dramatic proud 3/4-front baroque veil-flare showcase!
            const float env = fastSin(reactT * 3.1415926f);
            effYaw += env * 1.12f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            effPitch = clampf(effPitch - env * 0.14f, -0.52f, 0.52f);
            trickDy = -int(env * 3.5f);
            swimEffortPrev = 0.96f;
            phaseSpeed = 7.4f;
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
        } else if (page == 3) {
            // #3 Clownfish: bouncy anemone S-wiggle cheek-nuzzle + twin hearts!
            const float env = fastSin(reactT * 3.1415926f);
            rollTrickPrev = fastSin(reactT * 18.85f) * 0.16f * env;
            trickDx = int(fastSin(reactT * 12.566f) * 5.0f * env);
            trickDy = -int(fabsf(fastSin(reactT * 6.283f)) * 4.0f);
            effYaw += fastSin(reactT * 6.283f) * 0.45f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            eyePrev = EyeExpr::Happy;
            blushPrev = true;
            swimEffortPrev = 0.88f;
        } else if (page == 4) {
            // #4 Pearl Gourami: graceful 3/4 pitch bow + iridescent pearl-bubble kiss!
            const float env = fastSin(reactT * 3.1415926f);
            effYaw += env * 0.82f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            effPitch = clampf(effPitch + env * 0.20f, -0.52f, 0.52f);
            eatOpenPrev = (reactT < 0.45f) ? fastSin((reactT / 0.45f) * 3.1415926f) * 0.70f : 0.0f;
            trickDy = -int(env * 2.5f);
            eyePrev = EyeExpr::Happy;
            blushPrev = true;
        } else if (page == 7) {
            // #7 Neon Tetra: electric cyan strobe shimmer + snappy triple zig-zag dart!
            const float env = fastSin(reactT * 3.1415926f);
            trickDx = int(fastSin(reactT * 18.85f) * 6.5f * env);
            trickDy = int(fastCos(reactT * 12.566f) * 3.5f * env);
            swimEffortPrev = 1.0f;
            phaseSpeed = 9.4f;
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
        } else if (page == 11) {
            // #11 Lionfish: majestic 3/4-front coral-mane spine flare presentation!
            const float env = fastSin(reactT * 3.1415926f);
            effYaw += env * 0.96f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            trickDy = -int(env * 3.0f);
            swimEffortPrev = 0.86f;
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
        } else if (page == 14) {
            // #14 Starlight Jellyfish: 2-beat glowing pastel bell-pulse squeeze!
            const float beat = 0.5f + 0.5f * fastSin(reactT * 12.566f);
            phaseSpeed = 9.2f;
            trickDy = -int(fastSin(reactT * 3.1415926f) * 5.5f + beat * 2.5f);
            effYaw += fastSin(reactT * 6.283f) * 0.50f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
            swimEffortPrev = 0.92f;
        } else if (page == 15) {
            // #15 Sakura Axolotl: adorable front-facing smile (+75 deg) + rapid pink gill-flutter + head-tilt!
            const float env = fastSin(reactT * 3.1415926f);
            effYaw += env * 1.32f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            rollTrickPrev = fastSin(reactT * 12.566f) * 0.14f * env;
            trickDy = -int(env * 3.0f);
            phaseSpeed = 8.0f;
            eyePrev = EyeExpr::Happy;
            blushPrev = true;
        } else if (page == 20) {
            // Baby Beluga: joyful bow + blow glowing bubble ring!
            effPitch = clampf(effPitch + fastSin(reactT * 3.1415926f) * 0.22f, -0.52f, 0.52f);
            eatOpenPrev = (reactT < 0.36f) ? fastSin((reactT / 0.36f) * 3.1415926f) * 0.72f : 0.0f;
            eyePrev = EyeExpr::Happy;
            blushPrev = true;
            trickDy = int(fastSin(reactT * 3.1415926f) * 2.5f);
        } else if (page == 17) {
            // Sea Turtle: brief shy 3/4 shell-tuck -> joyful soaring power-flap surge!
            if (reactT < 0.30f) {
                quirkPrev = FishQuirk::TurtleTuck;
                effYaw += fastSin((reactT / 0.30f) * 3.1415926f) * 0.65f;
                while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
                while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
                eyePrev = EyeExpr::Happy;
                trickDy = 2;
                phaseSpeed = 2.0f;
            } else {
                const float soarT = (reactT - 0.30f) / 0.70f;
                trickDy = -int(fastSin(soarT * 3.1415926f) * 5.0f);
                eyePrev = EyeExpr::Starry;
                swimEffortPrev = 0.95f;
                phaseSpeed = 8.4f;
            }
        } else if (page == 18) {
            // Yellow Boxfish: turns +60 deg toward viewer with bouncy hover wiggle + staccato kiss bubbles!
            const float env = fastSin(reactT * 3.1415926f);
            effYaw += env * 1.05f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            eatOpenPrev = env * 0.76f;
            rollTrickPrev = fastSin(reactT * 25.13f) * 0.14f * (1.0f - reactT);
            trickDx = int(fastSin(reactT * 12.56f) * 2.5f);
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
        } else if (page == 1) {
            // Blue Tang: classic '?' Dory pause -> snappy zip dash!
            if (reactT < 0.38f) {
                eyePrev = EyeExpr::Surprised;
                phaseSpeed = 2.2f;
                rollTrickPrev = fastSin(reactT * 16.0f) * 0.07f;
            } else {
                const float zipT = (reactT - 0.38f) / 0.62f;
                trickDx = int(fastSin(zipT * 6.2831853f) * 7.5f * (1.0f - zipT * 0.4f));
                swimEffortPrev = 1.0f;
                eyePrev = EyeExpr::Happy;
                phaseSpeed = 9.2f;
            }
        } else if (page == 10) {
            // 3D Seahorse: joyful vertical 360-deg twirl + bouncy tail bob + spiralling bubbles!
            effYaw += smootherStep01(reactT) * 6.2831853f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            trickDy = -int(fastSin(reactT * 3.1415926f) * 6.0f);
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
            swimEffortPrev = 0.92f;
        } else if (page == 21) {
            // 3D Ice Leafy Seadragon: crystalline shimmer glide + gentle frost S-flourish!
            effYaw += fastSin(reactT * 6.2831853f) * 0.72f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            effPitch = clampf(effPitch - fastSin(reactT * 3.1415926f) * 0.18f, -0.52f, 0.52f);
            trickDy = -int(fastSin(reactT * 3.1415926f) * 4.5f);
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
            swimEffortPrev = 0.86f;
        } else if (page == 16) {
            // Coral Octopus: bouncy jet-squeeze + playful 180-deg wiggle + pastel galaxy ink puff ring!
            effYaw += fastSin(reactT * 6.2831853f) * 1.15f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            trickDy = -int(fastSin(reactT * 3.1415926f) * 5.0f);
            phaseSpeed = 8.4f;
            eyePrev = EyeExpr::Happy;
            blushPrev = true;
        } else if (isFlourishSp) {
            // Veil/ribbon stars (#0 Goldfish, #5 Guppy, #8 Angelfish, #9 Discus, #19 Koi): signature 360-deg flourish!
            effYaw += smootherStep01(reactT) * 6.2831853f;
            while (effYaw > 3.1415926f) effYaw -= 6.2831853f;
            while (effYaw <= -3.1415926f) effYaw += 6.2831853f;
            if (page == 5) {
                effPitch = clampf(effPitch + fastSin(reactT * 12.566f) * 0.14f, -0.52f, 0.52f); // Guppy fan-flutter wave!
            } else if (page == 8) {
                effPitch = clampf(effPitch - fastSin(reactT * 3.1415926f) * 0.18f, -0.52f, 0.52f); // Angelfish royal bow!
            } else if (page == 0) {
                hopPreview = fastSin(reactT * 3.1415926f) * 0.65f; // Goldfish bouncy barrel-hop!
            }
            eyePrev = EyeExpr::Starry;
            blushPrev = true;
            swimEffortPrev = (page == 9 || page == 19) ? 0.72f : 0.92f;
            trickDy = -int(fastSin(reactT * 3.1415926f) * (page == 0 ? 5.0f : 3.2f));
        } else {
            hopPreview = previewReact > 1.15f ? (1.6f - previewReact) / 0.45f : 0.0f;
            eyePrev = EyeExpr::Happy;
            blushPrev = true;
        }
    }

    // v36.0 Dynamic Species-Width & Yaw-Foreshortened Frosted-Glass Turntable Pedestal + Rim Hint!
    const float bobSin = sinf(time * 2.2f);
    const float cYaw = fastCos(effYaw);
    const float sYaw = fastSin(effYaw);
    float shadowAx = 11.5f, shadowCz = 7.5f;
    if (fish3d::FrontSpecs[page].enabled) {
        const auto &fs = fish3d::FrontSpecs[page];
        shadowAx = fs.axBase + fs.tailLenPx * 0.28f;
        shadowCz = fs.czBase * 1.05f;
    } else if (page == 17) {
        shadowAx = 14.5f; shadowCz = 11.2f;
    } else if (page == 14 || page == 16) {
        shadowAx = 10.5f; shadowCz = 9.5f;
    } else if (page == 15) {
        shadowAx = 13.0f; shadowCz = 8.0f;
    } else if (page == 10) {
        shadowAx = 8.6f; shadowCz = 6.8f;
    } else if (page == 20) {
        shadowAx = 19.5f; shadowCz = 11.2f;
    } else if (page == 21) {
        shadowAx = 12.2f; shadowCz = 7.4f;
    }
    const float projHalfW = sqrtf(shadowAx * shadowAx * cYaw * cYaw + shadowCz * shadowCz * sYaw * sYaw)
                          * prevScale * (1.0f + puffPreview * 0.22f);
    const int shRx = std::max(8, std::min(30, int(projHalfW * 0.94f) - int(bobSin * 1.5f)));
    const int shRy = std::max(3, std::min(6, 3 + int(fabsf(effPitch) * 3.8f)));
    const int shCx = stageCx + int(sYaw * 2.5f) + trickDx / 2;
    const int shCy = std::max(112, std::min(118, 115 + int(effPitch * 4.5f)));
    blendEllipse(p, stageCx, 116, 31, 6, rgb(104, 174, 196), 9u);
    blendEllipse(p, stageCx, 115, 29, 5, rgb(218, 248, 252), 5u);
    drawRadialWatercolorGlow(p, shCx, shCy, shRx, shRy, rgb(52, 118, 146), 7.8f - bobSin * 0.7f);
    {
        const uint16_t arcCol = previewSpinning ? rgb(244, 168, 52) : rgb(68, 142, 166);
        const uint16_t tickCol = previewSpinning ? rgb(255, 224, 134) : rgb(172, 232, 242);
        const unsigned arcA = previewSpinning ? 15u : 11u;
        // Subtle far perspective back-rim of the turntable platter behind the shadow!
        for (int ox = -28; ox <= 28; ox += 2) {
            const int ax = stageCx + ox;
            const int ay = 110 + (ox * ox) / 165;
            if (ax >= x + 168 && ax < x + 302 && ax >= 0 && ax < W && ay >= 40 && ay < H) {
                blendPixel(p[ay * W + ax], tickCol, previewSpinning ? 9u : 7u);
            }
        }
        // Crisp front 3D turntable bezel arc + graduated degree ticks!
        for (int ox = -30; ox <= 30; ++ox) {
            const int ax = stageCx + ox;
            const int ay = 123 - (ox * ox) / 165;
            if (ax >= x + 168 && ax < x + 302 && ax >= 0 && ax < W && ay >= 40 && ay < H) {
                const bool isTick = ((ox % 6) == 0);
                blendPixel(p[ay * W + ax], arcCol, arcA);
                if (isTick && ay + 1 < 133) blendPixel(p[(ay + 1) * W + ax], tickCol, arcA * 3u / 4u);
            }
        }
        // Subtle tiny left/right orbit-drag chevrons hugging the pedestal rim ends!
        const int chevL = stageCx - 34, chevR = stageCx + 34, chevY = 116;
        if (chevL >= x + 166 && chevL >= 2 && chevL < W - 2) {
            blendPixel(p[chevY * W + chevL], arcCol, arcA);
            blendPixel(p[(chevY - 1) * W + chevL + 1], arcCol, arcA);
            blendPixel(p[(chevY + 1) * W + chevL + 1], arcCol, arcA);
        }
        if (chevR <= x + 304 && chevR >= 2 && chevR < W - 2) {
            blendPixel(p[chevY * W + chevR], arcCol, arcA);
            blendPixel(p[(chevY - 1) * W + chevR - 1], arcCol, arcA);
            blendPixel(p[(chevY + 1) * W + chevR - 1], arcCol, arcA);
        }
        // Live glowing angle orb orbiting smoothly 360 deg around the 3D frosted-glass turntable platter!
        const int dotX = stageCx - int(sYaw * 26.0f);
        const int dotY = (cYaw >= 0.0f)
            ? (123 - ((dotX - stageCx) * (dotX - stageCx)) / 165)
            : (110 + ((dotX - stageCx) * (dotX - stageCx)) / 165);
        if (dotX >= 3 && dotX < W - 3 && dotY >= 40 && dotY < H - 3) {
            const unsigned orbA = (cYaw >= 0.0f) ? 15u : 9u;
            blendEllipse(p, dotX, dotY, previewSpinning ? 3 : 2, 2, previewSpinning ? rgb(255, 220, 126) : rgb(186, 240, 248), orbA / 2u);
            blendEllipse(p, dotX, dotY, previewSpinning ? 2 : 1, 1, previewSpinning ? rgb(252, 184, 64) : rgb(42, 122, 146), orbA);
        }
        // Subtle '360*' micro-hint tucked neatly in the bottom-right corner of the dome (unless egg-guardian or a wide nickname occupies it).
        const bool hasEggBadge = inTank && scene && scene->eggClutchActive() && scene->eggClutchSpecies() == page;
        const auto *nickPrev = scene ? scene->fishNicknameForSpecies(page) : nullptr;
        const int nickPrevW = nickPrev ? std::max(40, std::min(102, (nickPrev->width > 0 ? int(nickPrev->width) : asciiTextWidth(nickPrev->asciiFallback, 1)) + 10)) : 0;
        if (!hasEggBadge && nickPrevW < 80 && x + 281 >= 0 && x + 303 < W) {
            drawAsciiText(p, x + 281, 124, "360*", previewSpinning ? rgb(232, 146, 36) : rgb(52, 128, 150), 1);
        }
    }
    // Warm crisp 3D Studio Showcase Lighting (gives every Guide fish full 3D Fresnel relief & 3D spherical Puffers!)
    FishLighting studioLit{};
    studioLit.enabled = true;
    studioLit.hdShowcase = true;
    studioLit.depthZ = 0.94f;
    studioLit.rayLit = 0.65f;
    studioLit.nightAmt = 0.0f;
    studioLit.causticPhase = time * 1.1f;
    // Fixed studio key light so specular highlights & 3D shading roll smoothly across the spinning figurine!
    studioLit.lightDirX = -0.38f;
    studioLit.rimCol = rgb(246, 255, 242);
    studioLit.shadeCol = paleSpecies ? rgb(44, 96, 128) : rgb(54, 108, 138);
    studioLit.fogCol = paleSpecies ? rgb(146, 210, 226) : aquaBg;
    studioLit.sandBounce = 0.36f;
    studioLit.sandBounceCol = rgb(232, 252, 248);
    studioLit.sssCol = rgb(255, 244, 206);
    studioLit.inkRimCol = rgb(128, 174, 188);

    const int prevX = stageCx + int(float(prevOffXBase) * cYaw) + trickDx;
    const int prevY = 87 + prevOffYBase + int(bobSin * 2.2f) + trickDy;
    const float prevPhase = time * phaseSpeed;
    const float facingPrev = cYaw;
    const int8_t turnSidePrev = (sYaw >= 0.0f) ? 1 : -1;
    const float perspPrev = clampf(sYaw * 0.24f, -0.26f, 0.26f);
    // v37.0 All 22/22 species render in full 360-deg 3D -> zero faux 2D roll needed!
    const float exoticRollPrev = rollTrickPrev;

    // Octopus dreamy pastel galaxy ink ring renders gently behind the figurine!
    if (reacting && page == 16) {
        const float inkEnv = fastSin(reactT * 3.1415926f);
        const int inkR = 12 + int(reactT * 24.0f);
        const unsigned inkA = unsigned(std::max(1, int(inkEnv * 9.0f)));
        for (int k = 0; k < 6; ++k) {
            const float ang = float(k) * 1.0472f + reactT * 2.2f;
            const int ix = stageCx + int(fastCos(ang) * float(inkR));
            const int iy = prevY - int(reactT * 6.0f) + int(fastSin(ang) * float(inkR) * 0.62f);
            if (ix >= x + 170 && ix <= x + 300 && iy >= 48 && iy <= 122) {
                blendEllipse(p, ix, iy, 6 + (k & 1), 5, (k & 1) ? rgb(236, 178, 224) : rgb(188, 148, 232), inkA);
            }
        }
    }

    int hatX = prevX, hatY = prevY - 16;
    bool hatBehind = false;
    drawFish(p, page, prevX, prevY, facingPrev >= 0.0f ? 1 : -1, prevScale,
             prevPhase, false, puffPreview,
             reacting ? previewReact + 1.0f : 0.0f, 0.0f, 0.0f, hopPreview,
             nullptr, nullptr, nullptr, nullptr, 0, 0, quirkPrev, false,
             facingPrev, eyePrev, 0, 0, 0.0f, false, swimEffortPrev,
             effPitch, 0.0f, eatOpenPrev, 0.0f, 0.0f, 0.0f, time * 1.4f, 0.0f, 0.0f,
             false, exoticRollPrev, 0.0f, 0.0f, blushPrev, 0.0f,
             &studioLit, perspPrev, turnSidePrev, effYaw, &hatX, &hatY, &hatBehind, false, false,
             scene ? scene->speciesBellyPlump(page) : 0.0f);
    if (stars >= 3 && scene && !hatBehind) {
        const float hatTilt = exoticRollPrev + clampf(effPitch, -0.32f, 0.32f) * facingPrev;
        const float hatSc = clampf(prevScale * 0.85f, 0.92f, 1.18f);
        drawFishHat(p, hatX, std::max(48, hatY), scene->speciesHat(page),
                    scene->currentHoliday() == HolidayKind::Christmas, facingPrev < 0.0f,
                    16u, nullptr, nullptr, nullptr, 0, 0u, hatTilt, facingPrev, hatSc);
    }

    // Foreground signature trick visual FX inside the 3D water dome!
    if (reacting) {
        if (page == 20 && reactT > 0.12f) {
            // Beluga glowing floating bubble ring!
            const float ringP = clampf((reactT - 0.12f) / 0.88f, 0.0f, 1.0f);
            const int rx = std::min(x + 294, std::max(x + 178, prevX + int(cYaw * 16.0f)));
            const int ry = std::max(50, prevY - 6 - int(ringP * 26.0f));
            const int radX = 5 + int(ringP * 10.0f);
            const int radY = 3 + int(ringP * 5.0f);
            const unsigned ringA = unsigned(std::max(1, int((1.0f - ringP * 0.78f) * 14.0f)));
            for (int a = 0; a < 16; ++a) {
                const float th = float(a) * 0.3927f;
                const int px = rx + int(fastCos(th) * float(radX));
                const int py = ry + int(fastSin(th) * float(radY));
                if (px >= x + 168 && px <= x + 302 && py >= 44 && py <= 124) {
                    blendEllipse(p, px, py, 1, 1, rgb(238, 253, 255), ringA);
                }
            }
        } else if (page == 18) {
            // Boxfish 3 staggered rising staccato kiss bubbles!
            const int mouthX = prevX + int(cYaw * 14.0f);
            for (int b = 0; b < 3; ++b) {
                const float bt = reactT - float(b) * 0.16f;
                if (bt > 0.0f && bt < 0.82f) {
                    const int bx = std::min(x + 298, std::max(x + 174, mouthX + int(fastSin(bt * 9.0f + float(b)) * 3.0f)));
                    const int by = std::max(48, prevY - int(bt * 34.0f));
                    drawBubble(p, bx, by, 2 + (b == 2 ? 1 : 0), 0.0f);
                }
            }
        } else if (page == 1) {
            if (reactT < 0.38f) {
                drawFishMood(p, std::min(x + 292, prevX + 12), std::max(48, prevY - 18), FishMood::Question, time, 0.0f);
            } else {
                for (int b = 0; b < 3; ++b) {
                    const int bx = std::min(x + 298, std::max(x + 174, prevX - (b + 1) * 7));
                    const int by = std::max(50, prevY + (b - 1) * 4);
                    drawBubble(p, bx, by, 2, 0.0f);
                }
            }
        } else if (isPuffer(page)) {
            for (int b = 0; b < 4; ++b) {
                const float bt = fmodf(reactT * 1.4f + float(b) * 0.25f, 1.0f);
                const int bx = prevX + (b - 1) * 8 - 4;
                const int by = std::max(48, prevY - 4 - int(bt * 30.0f));
                if (page == 12 || page == 13) {
                    const uint16_t spCol = (page == 12) ? rgb(255, 224, 112) : rgb(216, 206, 255);
                    if (bx >= x + 170 && bx <= x + 300 && by >= 46 && by <= 122) {
                        blendEllipse(p, bx, by, 2, 2, spCol, 13u);
                        p[by * W + bx] = rgb(255, 255, 240);
                    }
                } else {
                    drawBubble(p, bx, by, (b & 1) ? 3 : 2, 0.0f);
                }
            }
        } else if (page == 2) {
            // Betta veil flare: 5 drifting rose-pearl silk petals!
            for (int k = 0; k < 5; ++k) {
                const float ang = reactT * 3.8f + float(k) * 1.2566f;
                const int sx = stageCx + int(fastCos(ang) * (20.0f + float(k & 1) * 7.0f));
                const int sy = prevY + int(fastSin(ang) * 13.0f) - int(reactT * 7.0f);
                if (sx >= x + 170 && sx <= x + 300 && sy >= 46 && sy <= 122) {
                    const unsigned a = unsigned(std::max(2, int(fastSin(reactT * 3.1415926f) * 13.0f)));
                    blendEllipse(p, sx, sy, 2, 1, (k & 1) ? rgb(255, 186, 212) : rgb(186, 244, 240), a);
                }
            }
        } else if (page == 3) {
            // Clownfish anemone nuzzle: twin floating rosy hearts!
            const unsigned hA = unsigned(std::max(1, int((1.0f - reactT * 0.65f) * 15.0f)));
            if (prevX >= x + 174 && prevX <= x + 292) {
                drawMiniHeart(p, prevX - 10, std::max(48, prevY - 12 - int(reactT * 16.0f)), hA);
                drawMiniHeart(p, prevX + 12, std::max(48, prevY - 16 - int(reactT * 20.0f)), hA);
            }
        } else if (page == 4) {
            // Pearl Gourami: 2 luminous iridescent pearl bubbles rising from mouth!
            const int mX = prevX + int(cYaw * 12.0f);
            for (int b = 0; b < 2; ++b) {
                const float bt = clampf(reactT * 1.2f - float(b) * 0.22f, 0.0f, 1.0f);
                if (bt > 0.02f) {
                    const int bx = std::min(x + 298, std::max(x + 174, mX + b * 5));
                    const int by = std::max(48, prevY - 4 - int(bt * 30.0f));
                    blendEllipse(p, bx, by, 4, 4, rgb(246, 232, 255), 8u);
                    drawBubble(p, bx, by, 3, 0.0f);
                }
            }
        } else if (page == 7) {
            // Neon Tetra: electric cyan-aqua zig-zag strobe sparkles!
            for (int k = 0; k < 5; ++k) {
                const int sx = std::min(x + 298, std::max(x + 172, prevX - 16 + k * 8));
                const int sy = std::max(48, std::min(120, prevY + ((k & 1) ? -5 : 5)));
                const unsigned a = unsigned(std::max(2, int(fastSin(reactT * 3.1415926f) * 14.0f)));
                blendEllipse(p, sx, sy, 2, 1, rgb(126, 246, 255), a);
            }
        } else if (page == 11) {
            // Lionfish coral-mane flare: expanding warm coral-gold ripple ring!
            const int radX = 12 + int(reactT * 26.0f);
            const int radY = 8 + int(reactT * 16.0f);
            const unsigned rA = unsigned(std::max(1, int((1.0f - reactT * 0.8f) * 12.0f)));
            for (int a = 0; a < 16; ++a) {
                const float th = float(a) * 0.3927f;
                const int px = stageCx + int(fastCos(th) * float(radX));
                const int py = prevY + int(fastSin(th) * float(radY));
                if (px >= x + 168 && px <= x + 302 && py >= 46 && py <= 122) {
                    blendEllipse(p, px, py, 1, 1, rgb(255, 206, 152), rA);
                }
            }
        } else if (page == 14) {
            // Starlight Jellyfish: expanding luminous pastel starlight halo ring!
            const int radX = 10 + int(reactT * 28.0f);
            const int radY = 8 + int(reactT * 18.0f);
            const unsigned rA = unsigned(std::max(2, int(fastSin(reactT * 3.1415926f) * 14.0f)));
            for (int a = 0; a < 16; ++a) {
                const float th = float(a) * 0.3927f + reactT * 1.4f;
                const int px = stageCx + int(fastCos(th) * float(radX));
                const int py = prevY + int(fastSin(th) * float(radY));
                if (px >= x + 168 && px <= x + 302 && py >= 46 && py <= 122) {
                    blendEllipse(p, px, py, 2, 1, (a & 1) ? rgb(224, 196, 255) : rgb(186, 246, 255), rA);
                }
            }
        } else if (page == 15) {
            // Sakura Axolotl: 5 drifting pink sakura petals + warm heart!
            const unsigned hA = unsigned(std::max(1, int((1.0f - reactT * 0.65f) * 15.0f)));
            if (prevX >= x + 174 && prevX <= x + 294) drawMiniHeart(p, prevX, std::max(48, prevY - 18 - int(reactT * 12.0f)), hA);
            for (int k = 0; k < 5; ++k) {
                const float ang = reactT * 3.6f + float(k) * 1.2566f;
                const int sx = stageCx + int(fastCos(ang) * (18.0f + float(k % 2) * 8.0f));
                const int sy = prevY + int(fastSin(ang) * 12.0f) - int(reactT * 8.0f);
                if (sx >= x + 170 && sx <= x + 300 && sy >= 46 && sy <= 122) {
                    const unsigned pA = unsigned(std::max(2, int(fastSin(reactT * 3.1415926f) * 14.0f)));
                    blendEllipse(p, sx, sy, 2, 1, (k & 1) ? rgb(255, 192, 222) : rgb(255, 224, 238), pA);
                }
            }
        } else if (page == 17 && reactT >= 0.30f) {
            for (int b = 0; b < 3; ++b) {
                const float bt = clampf((reactT - 0.30f) * 1.4f - float(b) * 0.15f, 0.0f, 1.0f);
                if (bt > 0.01f) {
                    drawBubble(p, prevX - 10 + b * 10, std::max(48, prevY + 4 - int(bt * 26.0f)), 2, 0.0f);
                }
            }
        } else if (page == 10) {
            // Seahorse vertical twirl: 4 spiralling bubbly sparkle droplets around its curly tail!
            for (int b = 0; b < 4; ++b) {
                const float bt = fmodf(reactT * 1.35f + float(b) * 0.25f, 1.0f);
                const float ang = bt * 6.2831853f + float(b) * 1.5708f;
                const int bx = std::min(x + 298, std::max(x + 174, prevX + int(fastCos(ang) * 14.0f)));
                const int by = std::max(48, prevY + 12 - int(bt * 36.0f));
                drawBubble(p, bx, by, (b & 1) ? 2 : 3, 0.0f);
            }
        } else if (page == 20) {
        shadowAx = 19.5f; shadowCz = 11.2f;
    } else if (page == 21) {
            // Ice Leafy Seadragon crystalline shimmer: 5 twinkling 4-point frost-crystal sparkles!
            for (int k = 0; k < 5; ++k) {
                const float ang = reactT * 4.2f + float(k) * 1.2566f;
                const int sx = stageCx + int(fastCos(ang) * (20.0f + float(k % 2) * 8.0f));
                const int sy = prevY + int(fastSin(ang) * 14.0f) - int(reactT * 8.0f);
                if (sx >= x + 170 && sx <= x + 300 && sx >= 2 && sx < W - 2 && sy >= 46 && sy <= 122) {
                    const float tw = fastSin(reactT * 3.1415926f);
                    const unsigned spA = unsigned(std::max(2, int(tw * 15.0f)));
                    const uint16_t iceCol = (k & 1) ? rgb(210, 246, 255) : rgb(255, 252, 238);
                    blendPixel(p[sy * W + sx - 2], iceCol, spA / 2u);
                    blendPixel(p[sy * W + sx - 1], iceCol, spA);
                    blendPixel(p[sy * W + sx + 1], iceCol, spA);
                    blendPixel(p[sy * W + sx + 2], iceCol, spA / 2u);
                    blendPixel(p[(sy - 1) * W + sx], iceCol, spA);
                    blendPixel(p[(sy + 1) * W + sx], iceCol, spA);
                    p[sy * W + sx] = rgb(255, 255, 255);
                }
            }
        } else if (isFlourishSp) {
            // Orbiting golden/silver sparkle motes (+ Zen/Discus golden lotus ripple ring around pedestal!)
            if (page == 9 || page == 19) {
                const int radX = 16 + int(reactT * 22.0f);
                const int radY = 4 + int(reactT * 4.0f);
                const unsigned rA = unsigned(std::max(1, int((1.0f - reactT * 0.78f) * 12.0f)));
                for (int a = 0; a < 16; ++a) {
                    const float th = float(a) * 0.3927f;
                    const int px = stageCx + int(fastCos(th) * float(radX));
                    const int py = 114 + int(fastSin(th) * float(radY));
                    if (px >= x + 168 && px <= x + 302 && py >= 46 && py <= 124) {
                        blendEllipse(p, px, py, 1, 1, rgb(255, 232, 146), rA);
                    }
                }
            }
            const uint16_t moteCol = (page == 8) ? rgb(222, 246, 255) : rgb(255, 236, 148);
            for (int k = 0; k < 4; ++k) {
                const float ang = reactT * 6.2831853f + float(k) * 1.5708f;
                const int sx = stageCx + int(fastCos(ang) * 28.0f);
                const int sy = prevY + int(fastSin(ang) * 15.0f) - int(reactT * 6.0f);
                if (sx >= x + 170 && sx <= x + 300 && sx >= 0 && sx < W && sy >= 46 && sy <= 122) {
                    const unsigned spA = unsigned(std::max(2, int(fastSin(reactT * 3.1415926f) * 15.0f)));
                    blendEllipse(p, sx, sy, 2, 2, moteCol, spA);
                    p[sy * W + sx] = rgb(255, 252, 232);
                }
            }
        } else if (page != 16) {
            const int hy = std::max(48, prevY - 14 - int(reactT * 14.0f));
            const unsigned hA = unsigned(std::max(1, int((1.0f - reactT * 0.65f) * 15.0f)));
            if (prevX >= x + 174 && prevX <= x + 296) drawMiniHeart(p, prevX + 10, hy, hA);
            drawBubble(p, prevX - 10, std::max(50, prevY - int(reactT * 20.0f)), 2, 0.0f);
        }
    }
    // Custom pet nickname ribbon tag neatly centered under the preview fish when assigned from Phone Studio 2.0!
    if (scene) {
        if (const auto *nick = scene->fishNicknameForSpecies(page)) {
            const int tw = nick->width > 0 ? int(nick->width) : asciiTextWidth(nick->asciiFallback, 1);
            const int nw = std::max(40, std::min(102, tw + 10));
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

    // Top-right [在缸中] stamp badge tucked cleanly at y=41..56 with full vertical clearance above tall fish & 3-star hats!
    const bool pinned = scene && scene->isPinned(page);
    if (inTank) {
        const int starExtra = pinned ? 12 : 0;
        const int bw = guide_text::badgeInTank.w + 10 + starExtra;
        const int bx = x + 303 - bw;
        roundedCard(p, bx, 41, bw, 16, 6, ink);
        roundedCard(p, bx + 1, 42, bw - 2, 14, 5, pinned ? rgb(255, 232, 146) : rgb(172, 236, 202));
        if (pinned) drawStarBadge(p, bx + 8, 49, true);
        drawLabel(p, bx + 5 + starExtra, 42 + (14 - guide_text::badgeInTank.h) / 2, guide_text::badgeInTank, ink);
    }

    // Title ink sits at y=42..63 (2px below y=40 inner top), subtitle ink at y=65..77 (1px clear above y=79 hat pill!).
    drawLabel(p, x + 22, 35, card[0], ink);
    drawLabel(p, x + 22, 60, card[1], tealSub);

    // Row 3: Explicit '亲密' label + 3 affection stars (clean breathing room above Row 4 fullness bar!)
    drawLabel(p, x + 22, 81, guide_text::lblAffection, tealSub);
    for (int s = 0; s < 3; ++s) {
        drawStarBadge(p, x + 54 + s * 14, 88, s < stars);
    }
    if (stars >= 3) {
        const uint8_t hStyle = scene ? scene->speciesHat(page) : 0;
        const auto &hLbl = hStyle == 1 ? guide_text::hatBow
                         : hStyle == 2 ? guide_text::hatPirate
                         : hStyle == 3 ? guide_text::hatSprout
                         : hStyle == 4 ? guide_text::hatNone
                         : hStyle == 5 ? guide_text::hatSanta : guide_text::hatCrown;
        const uint16_t hFill = hStyle == 1 ? rgb(255, 214, 232)
                             : hStyle == 2 ? rgb(214, 224, 246)
                             : hStyle == 3 ? rgb(198, 242, 198)
                             : hStyle == 4 ? rgb(232, 238, 240)
                             : hStyle == 5 ? rgb(255, 214, 216) : rgb(255, 234, 156);
        roundedCard(p, x + 96, 79, 66, 17, 7, ink);
        roundedCard(p, x + 98, 80, 62, 15, 5, hFill);
        const bool isXmas = scene && scene->currentHoliday() == HolidayKind::Christmas;
        const bool isSantaHat = (hStyle == 5) || (hStyle == 0 && isXmas);
        drawFishHat(p, x + (isSantaHat ? 109 : 107), isSantaHat ? 90 : 89, hStyle, isXmas, false);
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
    // Actual CJK ink inside 23px card[2]/card[3] labels occupies local rows 5..18, so y=142 & y=161 place
    // line 1 ink at 147..160 and line 2 ink at 166..179, leaving a clean 4px gap above the mood pill (y=184..197)!
    roundedCard(p, x + 10, 140, 300, 62, 11, ink);
    roundedCard(p, x + 12, 142, 296, 58, 9, paper);
    drawLabel(p, x + 24, 142, card[2], ink);
    drawLabel(p, x + 24, 161, card[3], ink);
    // Bottom-left compact Dual-Track Growth Stage + Belly Condition pills (y=184..197, cleanly clear of right mood pill!)
    if (scene) {
        const auto gs = scene->speciesGrowthStage(page);
        const auto &gLbl = gs == Scene::GrowthStage::Elder ? guide_text::stageElder
                         : gs == Scene::GrowthStage::Adult ? guide_text::stageAdult
                         : gs == Scene::GrowthStage::Young ? guide_text::stageYoung : guide_text::stageJuvenile;
        const uint16_t gBg = gs == Scene::GrowthStage::Elder ? rgb(255, 232, 168)
                           : gs == Scene::GrowthStage::Adult ? rgb(210, 244, 224)
                           : gs == Scene::GrowthStage::Young ? rgb(214, 240, 250) : rgb(228, 248, 212);
        const uint16_t gBar = gs == Scene::GrowthStage::Elder ? rgb(232, 152, 42)
                            : gs == Scene::GrowthStage::Adult ? rgb(66, 178, 128)
                            : gs == Scene::GrowthStage::Young ? rgb(74, 166, 198) : rgb(118, 188, 92);
        const bool isElder = (gs == Scene::GrowthStage::Elder);
        const int barSlotW = isElder ? 10 : 20;
        const int gw = int(gLbl.w) + 10 + barSlotW;
        const int gx = x + 20;
        roundedCard(p, gx, 184, gw, 14, 5, gBg);
        drawLabel(p, gx + 5, 184 + (14 - int(gLbl.h)) / 2, gLbl, ink);
        if (isElder) {
            drawStarBadge(p, gx + int(gLbl.w) + 11, 191, true);
        } else {
            const int bx0 = gx + int(gLbl.w) + 8;
            rect(p, bx0, 189, 16, 4, rgb(206, 222, 226));
            const int fillW = std::max(1, std::min(16, int(scene->speciesStageProgress(page) * 16.0f + 0.5f)));
            rect(p, bx0, 189, fillW, 4, gBar);
        }
        const auto bc = scene->speciesBodyCondition(page);
        const auto &bLbl = bc == Scene::BodyCondition::Chubby ? guide_text::bodyChubby
                         : bc == Scene::BodyCondition::Slim ? guide_text::bodySlim : guide_text::bodyBalanced;
        const uint16_t bBg = bc == Scene::BodyCondition::Chubby ? rgb(255, 226, 214)
                           : bc == Scene::BodyCondition::Slim ? rgb(228, 232, 248) : rgb(224, 244, 238);
        const uint16_t bCol = bc == Scene::BodyCondition::Chubby ? rgb(186, 86, 56)
                            : bc == Scene::BodyCondition::Slim ? rgb(86, 98, 152) : tealSub;
        const int bw = int(bLbl.w) + 10;
        const int bpx = gx + gw + 5;
        if (bpx + bw <= x + 206) {
            roundedCard(p, bpx, 184, bw, 14, 5, bBg);
            drawLabel(p, bpx + 5, 184 + (14 - int(bLbl.h)) / 2, bLbl, bCol);
        }
    }
    if (inTank && scene) {
        const uint8_t mc = scene->speciesMoodCode(page);
        const auto &mLbl = mc == 8 ? guide_text::moodChill
                         : mc == 7 ? guide_text::moodParade
                         : mc == 6 ? guide_text::moodGlassPeek
                         : mc == 5 ? guide_text::moodHiding
                         : mc == 4 ? guide_text::moodSunbathe
                         : mc == 3 ? guide_text::moodBestie
                         : mc == 2 ? guide_text::moodSleepy
                         : mc == 1 ? guide_text::moodHungry : guide_text::moodHappyFull;
        const uint16_t mBg = mc == 8 ? rgb(218, 242, 248)
                           : mc == 6 ? rgb(255, 224, 236)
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
        // v16.0 Parent Egg-Guardian live incubation badge: sits cleanly at bottom-right of preview card,
        // or lifts beside [在缸中] at y=41..56 whenever a custom nickname ribbon occupies the bottom!
        if (scene->eggClutchActive() && scene->eggClutchSpecies() == page) {
            char pctBuf[8];
            const int pct = std::max(1, std::min(99, int(scene->eggIncubationProgress() * 100.0f + 0.5f)));
            snprintf(pctBuf, sizeof(pctBuf), "%d%%", pct);
            const auto &egLbl = guide_text::eggGuardLabel;
            const int ew = int(egLbl.w) + asciiTextWidth(pctBuf, 1) + 14;
            const bool hasNick = (scene->fishNicknameForSpecies(page) != nullptr);
            const int inTankW = guide_text::badgeInTank.w + 10 + (pinned ? 12 : 0);
            const int ex = hasNick ? (x + 303 - inTankW - ew - 4) : (x + 300 - ew);
            const int ey = hasNick ? 42 : 114;
            roundedCard(p, ex - 1, ey - 1, ew + 2, 16, 6, rgb(196, 134, 34));
            roundedCard(p, ex, ey, ew, 14, 5, rgb(255, 244, 200));
            drawLabel(p, ex + 5, ey + (14 - int(egLbl.h)) / 2, egLbl, rgb(168, 92, 24));
            drawAsciiText(p, ex + 8 + int(egLbl.w), ey + 4, pctBuf, ink, 1);
        }
    }
}

static void drawMysteryCard(uint16_t *p, unsigned hiddenIndex, float time, int x,
                            const Scene *scene, float previewReact = 0.0f) {
    const unsigned idx = hiddenIndex < HiddenSpeciesCount ? hiddenIndex : 0;
    const unsigned sp = speciesForHiddenSlot(idx);
    const auto *card = guide_text::mysteryCards[idx];
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t sky = rgb(104, 132, 176);
    const uint16_t halo = rgb(128, 156, 200);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t starCol = rgb(255, 240, 178);
    const uint16_t spRim = (idx == 1) ? rgb(255, 198, 224)   // #15 Sakura Axolotl pink halo
                         : (idx == 3) ? rgb(164, 240, 255)   // #21 Ice Seadragon glacier-cyan halo
                         : (idx == 0) ? rgb(216, 198, 255)   // #14 Starlight Jellyfish lavender halo
                         : rgb(198, 242, 252);               // #20 Baby Beluga moon-pearl halo
    const float shimmer = (previewReact > 0.01f) ? fastSin(clampf(previewReact * 1.9f, 0.0f, 3.1415926f)) : 0.0f;

    roundedCard(p, x + 10, 40, 300, 94, 12, ink);
    roundedCard(p, x + 12, 42, 296, 90, 10, sky);
    const int stageCx = x + 236;
    const int stageCy = 87;
    // v40.0 True 3D Procedural Silhouette Preview (+0 B DRAM: renders actual 3D species mesh over sentinel key, then remaps luminance to velvety moonlit indigo + species rim!)
    {
        constexpr uint16_t keyCol = uint16_t((9u << 11) | (25u << 5) | 18u); // rgb(72,100,144) — unique sentinel outside lit fish gamut!
        const int bx0 = std::max(0, std::max(x + 172, stageCx - 58));
        const int bx1 = std::min(W - 1, std::min(x + 305, stageCx + 58));
        const int by0 = 43, by1 = 130;
        if (bx0 < bx1) {
            for (int sy = by0; sy <= by1; ++sy) {
                uint16_t *row = p + sy * W;
                for (int sx = bx0; sx <= bx1; ++sx) row[sx] = keyCol;
            }
            const float silYaw = fastSin(time * 1.15f) * 0.24f + shimmer * fastSin(previewReact * 9.0f) * 0.42f;
            const float silScale = (sp == 21) ? 1.16f : (sp == 14 ? 1.18f : 1.22f);
            FishLighting silLit{};
            silLit.enabled = true;
            silLit.hdShowcase = true;
            silLit.depthZ = 0.94f;
            silLit.rayLit = 0.72f;
            silLit.nightAmt = 0.0f;
            silLit.causticPhase = time * 0.8f;
            silLit.lightDirX = -0.35f;
            silLit.rimCol = rgb(252, 255, 255);
            silLit.shadeCol = rgb(62, 92, 134);
            silLit.fogCol = halo;
            silLit.sandBounce = 0.28f;
            silLit.sandBounceCol = rgb(232, 248, 255);
            silLit.sssCol = rgb(255, 244, 224);
            silLit.inkRimCol = rgb(132, 168, 206);
            drawFish(p, sp, stageCx, stageCy + int(fastSin(time * 2.1f) * 2.0f),
                     fastCos(silYaw) >= 0.0f ? 1 : -1, silScale, time * 2.2f,
                     false, 0.0f, shimmer * 1.4f, 0.0f, 0.0f, 0.0f,
                     nullptr, nullptr, nullptr, nullptr, 0, 0, FishQuirk::None, false,
                     fastCos(silYaw), EyeExpr::Normal, 0, 0, 0.0f, false, 0.44f,
                     0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, time * 1.4f, 0.0f, 0.0f,
                     false, 0.0f, 0.0f, 0.0f, false, 0.0f, &silLit,
                     clampf(fastSin(silYaw) * 0.20f, -0.22f, 0.22f),
                     fastSin(silYaw) >= 0.0f ? 1 : -1, silYaw);
            const uint16_t silCore = rgb(44, 62, 104);
            const uint16_t silMid  = rgb(64, 88, 138);
            const uint16_t silEdge = mixRgb565(rgb(112, 146, 198), spRim, static_cast<unsigned>(6 + shimmer * 6.0f));
            for (int sy = by0; sy <= by1; ++sy) {
                uint16_t *row = p + sy * W;
                const int dy = sy - stageCy;
                const float dyN = float(dy) * (1.0f / 38.0f);
                for (int sx = bx0; sx <= bx1; ++sx) {
                    const uint16_t cur = row[sx];
                    if (cur == keyCol) {
                        const float dxN = float(sx - stageCx) * (1.0f / 54.0f);
                        const float d2 = dxN * dxN + dyN * dyN;
                        if (d2 < 0.96f) {
                            const unsigned hMix = static_cast<unsigned>(clampf((1.0f - d2) * (12.0f + shimmer * 4.0f), 0.0f, 15.0f));
                            uint16_t bg = mixRgb565(sky, halo, hMix);
                            if (d2 < 0.45f) {
                                const unsigned rMix = static_cast<unsigned>(clampf((0.45f - d2) * (9.0f + shimmer * 9.0f), 0.0f, 7.0f));
                                blendPixel(bg, spRim, rMix);
                            }
                            row[sx] = bg;
                        } else {
                            row[sx] = sky;
                        }
                    } else {
                        // Remap 3D fish luminance into velvety indigo mystery silhouette preserving 3D sculptural depth!
                        const unsigned r5 = (cur >> 11) & 31u;
                        const unsigned g6 = (cur >> 5) & 63u;
                        const unsigned b5 = cur & 31u;
                        const unsigned lum = (r5 * 2u + g6 + b5 * 2u); // 0..187
                        const unsigned t16 = std::min(15u, lum / 12u);
                        row[sx] = (t16 < 8u) ? mixRgb565(silCore, silMid, t16 * 2u)
                                             : mixRgb565(silMid, silEdge, (t16 - 8u) * 2u);
                    }
                }
            }
        }
    }
    for (int s = 0; s < 5; ++s) {
        const int sx = x + 178 + s * 25;
        const int sy = 55 + (s % 3) * 24 + int(fastSin(time * 2.0f + float(s)) * 2.0f);
        const uint16_t stC = (shimmer > 0.1f && (s & 1)) ? spRim : starCol;
        if (sx >= 1 && sx < W - 1 && sy >= 1 && sy < H - 1) {
            rect(p, sx - 1, sy, 3, 1, stC);
            rect(p, sx, sy - 1, 1, 3, stC);
        }
    }
    // Floating translucent cream '?' mystery emblem tucked cleanly at top-right of silhouette dome!
    roundedCard(p, stageCx + 34, 47, 19, 19, 8, ink);
    roundedCard(p, stageCx + 35, 48, 17, 17, 7, shimmer > 0.1f ? spRim : rgb(78, 106, 154));
    drawAsciiText(p, stageCx + 41, 52, "?", shimmer > 0.1f ? ink : cream, 1);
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
            const unsigned goal = (scene->theme() == TankTheme::Sakura) ? 3u : 6u;
            l1 = &guide_text::progFeed;   snprintf(v1, sizeof(v1), "%u/%u", std::min<unsigned>(goal, scene->meals), goal);
            l2 = &guide_text::progPet;    snprintf(v2, sizeof(v2), "%u/%u", std::min<unsigned>(goal, scene->pets), goal);
        } else if (idx == 2) {
            l1 = &guide_text::progFocus;  snprintf(v1, sizeof(v1), "%u/1", std::min<unsigned>(1, scene->focusSessions));
            l2 = &guide_text::progCall;   snprintf(v2, sizeof(v2), "%u/3", std::min<unsigned>(3, scene->photoCalls));
        } else {
            l1 = &guide_text::progAurora; snprintf(v1, sizeof(v1), "%u/20s", std::min<unsigned>(20, unsigned(scene->auroraVisitSeconds())));
            l2 = &guide_text::progNightPop; snprintf(v2, sizeof(v2), "%u/4", std::min<unsigned>(4, scene->nightBubblePopCount()));
        }
        roundedCard(p, x + 18, 99, 152, 23, 8, shimmer > 0.1f ? spRim : ink);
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

static void drawScaledSpriteThumb(uint16_t *p, const uint32_t *pix, int sw, int sh, int cx, int cy, int maxDim, bool dim = false) {
    if (!p || !pix || sw <= 0 || sh <= 0) return;
    int dw = sw, dh = sh;
    if (dw > maxDim || dh > maxDim) {
        if (dw >= dh) { dh = std::max(1, sh * maxDim / sw); dw = maxDim; }
        else { dw = std::max(1, sw * maxDim / sh); dh = maxDim; }
    }
    const int left = cx - dw / 2, top = cy - dh / 2;
    for (int dy = 0; dy < dh; ++dy) {
        const int py = top + dy;
        if (py < 0 || py >= H) continue;
        const int sy = std::min(sh - 1, (dy * sh) / dh);
        const uint32_t *srow = pix + sy * sw;
        uint16_t *drow = p + py * W;
        for (int dx = 0; dx < dw; ++dx) {
            const int px = left + dx;
            if (px < 0 || px >= W) continue;
            const int sx = std::min(sw - 1, (dx * sw) / dw);
            const uint32_t packed = srow[sx];
            const unsigned a4 = (packed >> 16) & 15u;
            if (a4 == 0u) continue;
            uint16_t c = uint16_t(packed);
            unsigned a16 = a4 + (a4 >> 3);
            if (dim) {
                const uint32_t s = packRgb565(c);
                const uint32_t gray = packRgb565(rgb(206, 218, 222));
                const uint32_t m = ((s * 7u + gray * 9u + 0x01004008u) >> 4) & 0x07E0F81Fu;
                c = uint16_t(m | (m >> 16));
                a16 = std::max(1u, a16 * 11u / 16u);
            }
            if (a16 >= 16u) drow[px] = c;
            else blendPixel(drow[px], c, a16);
        }
    }
}

static void drawCharmShelfCard(uint16_t *p, float time, int x, const Scene *scene, uint8_t sceneryTab = 0) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t mint = rgb(168, 236, 206);
    const uint16_t softAqua = rgb(214, 244, 246);
    const uint16_t dimBg = rgb(228, 236, 238);
    const uint16_t tealSub = rgb(44, 112, 128);
    const uint16_t greenAct = rgb(28, 114, 92);
    const uint16_t dimInk = rgb(124, 146, 156);
    const uint16_t goldFill = rgb(255, 232, 152);
    const uint8_t tab = sceneryTab <= 2 ? sceneryTab : 0;

    roundedCard(p, x + 10, 40, 300, 163, 12, ink);
    roundedCard(p, x + 12, 42, 296, 159, 10, cream);

    // Top row: 3 sub-tab pills with live active counts [伙伴 2/4] [造景 2/4] [挂件 2/4] + right [随机搭配]!
    const guide_text::Label *subTabs[3] = {
        &guide_text::scnTabCritter, &guide_text::scnTabProp, &guide_text::scnTabCharm
    };
    const uint8_t pm = scene ? scene->propMask() : Scene::AllSeabedPropsMask;
    const uint8_t cm = scene ? scene->equippedCharms() : 0u;
    auto pop4 = [](uint8_t m) -> unsigned {
        unsigned c = 0;
        for (int b = 0; b < 4; ++b) c += ((m >> b) & 1u);
        return c;
    };
    const unsigned tabCnts[3] = {pop4(pm & 0x0Fu), pop4((pm >> 4) & 0x0Fu), pop4(cm & 0x0Fu)};
    for (int t = 0; t < 3; ++t) {
        const int tx = x + 16 + t * 65;
        const bool isAct = (t == int(tab));
        roundedCard(p, tx, 45, 61, 21, 7, isAct ? rgb(46, 146, 124) : ink);
        roundedCard(p, tx + 2, 47, 57, 17, 5, isAct ? mint : rgb(236, 244, 244));
        char cBuf[6];
        snprintf(cBuf, sizeof(cBuf), "%u/4", tabCnts[t]);
        const int cw = asciiTextWidth(cBuf, 1);
        const int totW = int(subTabs[t]->w) + 3 + cw;
        const int sx = tx + 2 + std::max(1, (57 - totW) / 2);
        drawLabel(p, sx, 47 + (17 - int(subTabs[t]->h)) / 2, *subTabs[t], isAct ? ink : tealSub);
        drawAsciiText(p, sx + int(subTabs[t]->w) + 3, 52, cBuf, isAct ? greenAct : dimInk, 1);
    }
    roundedCard(p, x + 220, 45, 84, 21, 7, ink);
    roundedCard(p, x + 222, 47, 80, 17, 5, goldFill);
    drawLabel(p, x + 222 + (80 - int(guide_text::scnBtnRand.w)) / 2,
              47 + (17 - int(guide_text::scnBtnRand.h)) / 2, guide_text::scnBtnRand, ink);

    // Middle 2x2 Big Item Cards (each 138x46px with real hand-painted sprite medallion!)
    const guide_text::Label *critterNames[4] = {
        &guide_text::scnCrab, &guide_text::scnHermit, &guide_text::scnSnail, &guide_text::scnEels
    };
    const guide_text::Label *propNames[4] = {
        &guide_text::scnClam, &guide_text::scnAnemone, &guide_text::scnChest, &guide_text::scnAirStone
    };
    const guide_text::Label *charmNames[SeabedCharmCount] = {
        &guide_text::charmStar, &guide_text::charmShell,
        &guide_text::charmClover, &guide_text::charmBottle,
    };
    const guide_text::Label *charmLocks[SeabedCharmCount] = {
        &guide_text::charmLock0, &guide_text::charmLock1,
        &guide_text::charmLock2, &guide_text::charmLock3,
    };
    for (int i = 0; i < 4; ++i) {
        const int col = i % 2, row = i / 2;
        const int bx = x + 18 + col * 146;
        const int by = 71 + row * 52;
        bool unlocked = true;
        bool active = false;
        const guide_text::Label *title = nullptr;
        if (tab == 0) {
            title = critterNames[i];
            active = !scene || scene->propEnabled(uint8_t(1u << i));
        } else if (tab == 1) {
            title = propNames[i];
            active = !scene || scene->propEnabled(uint8_t(1u << (4 + i)));
        } else {
            title = charmNames[i];
            unlocked = scene && scene->isCharmUnlocked(uint8_t(i));
            active = scene && scene->isCharmEquipped(uint8_t(i));
        }
        roundedCard(p, bx, by, 138, 46, 10, active ? rgb(46, 146, 124) : ink);
        roundedCard(p, bx + 2, by + 2, 134, 42, 8, active ? mint : (unlocked ? (tab == 2 ? softAqua : dimBg) : dimBg));
        if (active && bx + 8 >= 0 && bx + 130 < W) span(p, by + 3, bx + 8, bx + 130, rgb(206, 250, 230));
        const int icx = bx + 24, icy = by + 23;
        ellipse(p, icx, icy, 15, 15, active ? rgb(124, 214, 186) : rgb(206, 224, 226));
        ellipse(p, icx, icy, 14, 14, active ? rgb(242, 255, 248) : cream);
        if (tab == 0) {
            if (i == 0) drawScaledSpriteThumb(p, prop_sprites::crab.pixels, prop_sprites::crab.width, prop_sprites::crab.height, icx, icy, 24, !active);
            else if (i == 1) drawScaledSpriteThumb(p, v4_sprites::hermit_crab.pixels, v4_sprites::hermit_crab.width, v4_sprites::hermit_crab.height, icx, icy, 24, !active);
            else if (i == 2) drawScaledSpriteThumb(p, v4_sprites::golden_snail.pixels, v4_sprites::golden_snail.width, v4_sprites::golden_snail.height, icx, icy, 23, !active);
            else drawScaledSpriteThumb(p, v4_sprites::eel_striped.pixels, v4_sprites::eel_striped.width, v4_sprites::eel_striped.height, icx, icy, 24, !active);
        } else if (tab == 1) {
            if (i == 0) drawScaledSpriteThumb(p, prop_sprites::clam_open.pixels, prop_sprites::clam_open.width, prop_sprites::clam_open.height, icx, icy, 24, !active);
            else if (i == 1) drawScaledSpriteThumb(p, v4_sprites::anemone.pixels, v4_sprites::anemone.width, v4_sprites::anemone.height, icx, icy, 23, !active);
            else if (i == 2) drawScaledSpriteThumb(p, v4_sprites::treasure_chest.pixels, v4_sprites::treasure_chest.width, v4_sprites::treasure_chest.height, icx, icy, 23, !active);
            else drawScaledSpriteThumb(p, v4_sprites::air_stone.pixels, v4_sprites::air_stone.width, v4_sprites::air_stone.height, icx, icy, 24, !active);
        } else {
            if (unlocked) {
                if (i == 0) drawScaledSpriteThumb(p, v4_sprites::charm_starfish.pixels, v4_sprites::charm_starfish.width, v4_sprites::charm_starfish.height, icx, icy, 22, !active);
                else if (i == 1) drawScaledSpriteThumb(p, v4_sprites::charm_scallop.pixels, v4_sprites::charm_scallop.width, v4_sprites::charm_scallop.height, icx, icy, 22, !active);
                else if (i == 2) drawScaledSpriteThumb(p, v4_sprites::charm_clover.pixels, v4_sprites::charm_clover.width, v4_sprites::charm_clover.height, icx, icy, 22, !active);
                else {
                    auto sp = wonder_sprites::bottle;
                    const uint32_t *px = sp.pixels ? sp.pixels : aquarium::getWonderPixels(sp.id);
                    if (px) {
                        sp.pixels = px;
                        drawWonderSprite(p, sp, icx, icy, false, active ? 16 : 11, 0, 0, 0, 0, 0);
                    }
                }
            } else {
                drawQuestionMark(p, icx, icy);
            }
        }
        drawLabel(p, bx + 45, by + 7, *title, unlocked ? (active ? ink : (tab == 2 ? ink : tealSub)) : dimInk);
        if (!unlocked) {
            drawLabel(p, bx + 45, by + 25, *charmLocks[i], dimInk);
        } else if (active) {
            drawStarBadge(p, bx + 51, by + 31, true);
            const auto &stLbl = (tab == 2) ? guide_text::charmPlaced : guide_text::badgeInTank;
            drawLabel(p, bx + 60, by + 25, stLbl, greenAct);
        } else {
            const auto &stLbl = (tab == 2) ? guide_text::charmTapPut : guide_text::scnHidden;
            drawLabel(p, bx + 45, by + 25, stLbl, tab == 2 ? tealSub : dimInk);
        }
    }

    // Bottom control row inside card: Left [每日随机:开/关] + Right [极简留白/全部请出] (or [清空挂件] on 挂件 tab)!
    const bool autoRot = !scene || scene->dailySceneryRotateEnabled();
    roundedCard(p, x + 18, 176, 144, 21, 7, autoRot ? rgb(46, 146, 124) : ink);
    roundedCard(p, x + 20, 178, 140, 17, 5, autoRot ? rgb(196, 244, 218) : dimBg);
    const auto &rotLbl = autoRot ? guide_text::scnAutoOn : guide_text::scnAutoOff;
    drawLabel(p, x + 20 + (140 - int(rotLbl.w)) / 2, 178 + (17 - int(rotLbl.h)) / 2, rotLbl, autoRot ? greenAct : dimInk);

    const bool allPropsOn = !scene || scene->propMask() == Scene::AllSeabedPropsMask;
    const bool anyCharm = scene && scene->equippedCharms() != 0;
    const auto &rightLbl = (tab == 2) ? guide_text::scnClearCharm
                         : (allPropsOn ? guide_text::scnMinimal : guide_text::scnAllShow);
    const uint16_t rightBg = (tab == 2) ? (anyCharm ? rgb(252, 218, 224) : dimBg)
                           : (allPropsOn ? rgb(246, 232, 214) : softAqua);
    roundedCard(p, x + 170, 176, 132, 21, 7, ink);
    roundedCard(p, x + 172, 178, 128, 17, 5, rightBg);
    drawLabel(p, x + 172 + (128 - int(rightLbl.w)) / 2, 178 + (17 - int(rightLbl.h)) / 2, rightLbl,
              (tab == 2 && !anyCharm) ? dimInk : ink);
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
    // v19.0 7-Day Focus History pastel mini spark-chart nested cleanly inside the Focus tile middle gap!
    if (scene) {
        const int focusValW = asciiTextWidth(bFocus, 1) + (hasFocusMins ? 0 : (guide_text::archTimesUnit.w + 2));
        if (focusValW <= 42) {
            const int fx0 = x + 18 + 60; // Left label ends ~+56, value starts >= +88
            const int fBaseY = 44 + 22 + 15;
            uint16_t maxM = 25u;
            for (int d = 0; d < 7; ++d) {
                if (scene->focusWeekDayMinutes(d) > maxM) maxM = scene->focusWeekDayMinutes(d);
            }
            for (int d = 0; d < 7; ++d) {
                const uint16_t dm = scene->focusWeekDayMinutes(d);
                const int bh = dm > 0 ? std::max(3, std::min(11, int((uint32_t(dm) * 11u + maxM - 1u) / maxM))) : 2;
                const int bxBar = fx0 + d * 4;
                const uint16_t col = dm == 0 ? rgb(232, 198, 188)
                                   : (d == 6 ? rgb(242, 114, 88) : rgb(72, 174, 168));
                rect(p, bxBar, fBaseY - bh + 1, 3, bh, col);
                if (dm > 0 && d == 6 && bxBar + 1 >= 0 && bxBar + 1 < W && fBaseY - bh + 1 >= 0 && fBaseY - bh + 1 < H) {
                    p[(fBaseY - bh + 1) * W + bxBar + 1] = rgb(255, 222, 176);
                }
            }
        }
    }
    if (scene && (scene->hatchedFryCount() > 0 || scene->totalBloomsCount() > 0)) {
        char bEco[16];
        snprintf(bEco, sizeof(bEco), "%u/%u", unsigned(scene->hatchedFryCount()), unsigned(scene->totalBloomsCount()));
        drawTile(1, 1, guide_text::archEco, bEco, nullptr, rgb(206, 244, 224));
    } else {
        drawTile(1, 1, guide_text::archClean, bClean, &guide_text::archTimesUnit, rgb(206, 244, 224));
    }
    drawTile(0, 2, guide_text::archFish, bFish, nullptr, rgb(230, 232, 252));
    drawTile(1, 2, guide_text::archWonder, bWond, nullptr, rgb(255, 238, 212));

    // Compact live Weather/Date + Wi-Fi/Tank Status bar (y=110..146, height 36px -> zero bottom-border collision!)
    const int wy = 110;
    roundedCard(p, x + 18, wy, 282, 36, 7, ink);
    roundedCard(p, x + 20, wy + 2, 278, 32, 5, rgb(206, 240, 248));
    drawLabel(p, x + 26, wy + 1, guide_text::archWeather, tealSub);
    if (scene && scene->hasRealTemp()) {
        const auto wk = scene->liveWeatherKind();
        const auto &wLbl = wk == WeatherKind::Clear ? guide_text::wClear
                         : wk == WeatherKind::Rain ? guide_text::wRain
                         : wk == WeatherKind::Snow ? guide_text::wSnow
                         : wk == WeatherKind::Windy ? guide_text::wWindy : guide_text::wCloudy;
        char tBuf[24];
        if (scene->hasDailyTempRange()) {
            snprintf(tBuf, sizeof(tBuf), "%d* %d~%d*", int(scene->realTemperatureC()),
                     int(scene->dailyTempMinC()), int(scene->dailyTempMaxC()));
        } else {
            snprintf(tBuf, sizeof(tBuf), "%d*C", int(scene->realTemperatureC()));
        }
        drawAsciiText(p, x + 84, wy + 5, tBuf, ink, 1);
        const int afterT = x + 89 + asciiTextWidth(tBuf, 1);
        drawLabel(p, afterT, wy + 1, wLbl, ink);
        if (scene->needsUmbrellaToday() && afterT + int(wLbl.w) + int(guide_text::badgeUmbrella.w) + 10 < x + 240) {
            const int ux = afterT + int(wLbl.w) + 5;
            roundedCard(p, ux, wy + 3, int(guide_text::badgeUmbrella.w) + 8, 13, 4, rgb(174, 214, 248));
            drawLabel(p, ux + 4, wy + 2 + (14 - int(guide_text::badgeUmbrella.h)) / 2, guide_text::badgeUmbrella, ink);
        }
    } else {
        drawLabel(p, x + 84, wy + 1, guide_text::archNoWeather, rgb(118, 146, 156));
    }
    if (scene && scene->calendarDate().valid()) {
        const auto d = scene->calendarDate();
        char dBuf[16];
        snprintf(dBuf, sizeof(dBuf), "%02u/%02u", unsigned(d.month), unsigned(d.day));
        drawAsciiText(p, x + 242, wy + 5, dBuf, tealSub, 1);
        const SeasonKind sn = scene->seasonKind();
        const auto &sLbl = sn == SeasonKind::Spring ? guide_text::seasonSpring
                         : sn == SeasonKind::Summer ? guide_text::seasonSummer
                         : sn == SeasonKind::Autumn ? guide_text::seasonAutumn : guide_text::seasonWinter;
        const uint16_t sBg = sn == SeasonKind::Spring ? rgb(255, 222, 232)
                           : sn == SeasonKind::Summer ? rgb(212, 248, 226)
                           : sn == SeasonKind::Autumn ? rgb(255, 228, 184) : rgb(210, 236, 255);
        roundedCard(p, x + 276, wy + 3, 18, 13, 4, sBg);
        drawLabel(p, x + 276 + (18 - int(sLbl.w)) / 2, wy + 2 + (14 - int(sLbl.h)) / 2, sLbl, ink);
    }
    span(p, wy + 18, x + 26, x + 292, rgb(166, 214, 224));
    drawLabel(p, x + 26, wy + 18, guide_text::archNet, tealSub);
    int netRightLimit = x + 290;
    if (scene) {
        const bool hungry = scene->tankHasHungryFish();
        const auto &stLbl = hungry ? guide_text::archHungry : guide_text::archCozy;
        const uint16_t stCol = hungry ? rgb(198, 76, 68) : rgb(38, 128, 108);
        const int rx = x + 290 - stLbl.w;
        drawLabel(p, rx, wy + 18, stLbl, stCol);
        const bool showStar = (scene->crownedFishCount() > 0 && !hungry);
        if (showStar) {
            drawStarBadge(p, rx - 10, wy + 24, true);
        }
        netRightLimit = rx - (showStar ? 18 : 8);
    }
    const char *ssid = scene ? scene->networkSsid() : "";
    if (ssid && ssid[0]) {
        const int sm = scene->lastSyncMinutes();
        const int timeChars = (sm >= 0) ? 6 : 0;
        const int availChars = std::max(8, (netRightLimit - (x + 56)) / 6);
        const int maxSsid = std::max(6, std::min(18, availChars - timeChars));
        char shortSsid[20]{};
        formatCompactSsid(ssid, maxSsid, shortSsid, sizeof(shortSsid));
        char netBuf[32];
        if (sm >= 0) snprintf(netBuf, sizeof(netBuf), "%s %02d:%02d", shortSsid, (sm / 60) % 24, sm % 60);
        else snprintf(netBuf, sizeof(netBuf), "%s", shortSsid);
        drawAsciiText(p, x + 56, wy + 22, netBuf, ink, 1);
    } else {
        drawLabel(p, x + 56, wy + 18, guide_text::archUnsetWifi, rgb(118, 146, 156));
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
        if (lit && bx + 7 >= 0 && bx + 7 < W && my + 11 >= 0 && my + 11 < H) {
            p[(my + 11) * W + bx + 7] = rgb(255, 254, 242);
        }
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

const char *phoneStudioSsid() { return guide_text::studioSsid; }

void drawPhoneStudioOverlay(uint16_t *p, float time, const char *ip, StudioNetwork mode) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78), teal = rgb(44, 112, 128);
    const uint16_t cream = rgb(255, 250, 236), mint = rgb(194, 242, 216);
    roundedCard(p, 8, 9, 304, 222, 14, ink);
    roundedCard(p, 10, 11, 300, 218, 12, cream);
    auto center = [&](int x, int y, const guide_text::Label &label, uint16_t color) {
        drawLabel(p, x - int(label.w) / 2, y - int(label.h) / 2, label, color);
    };
    const bool waiting = mode == StudioNetwork::Connecting;
    if (waiting || mode == StudioNetwork::Unavailable || !ip || !ip[0] || !std::strcmp(ip, "0.0.0.0")) {
        if (waiting) {
            for (int i = 0; i < 3; ++i)
                ellipse(p, 144 + 16*i, 76, 4, 4, int(time * 3.f) % 3 == i ? teal : mint);
        } else {
            center(160, 203, guide_text::studioExit, teal);
        }
        center(160, 112, waiting ? guide_text::studioWaiting : guide_text::studioUnavailable, ink);
        return;
    }

    const bool hotspot = mode == StudioNetwork::Hotspot;
    center(101, hotspot ? 25 : 32, guide_text::studioTitle, ink);
    roundedCard(p, 18, hotspot ? 39 : 49, 166, hotspot ? 99 : 82, 9, rgb(218, 244, 247));
    if (hotspot) {
        center(101, 50, guide_text::studioJoin, teal);
        center(101, 70, guide_text::studioNetwork, ink);
        center(101, 88, guide_text::studioPassword, teal);
        // Keep the full password centered on its own line with at least 10 px on either side.
        const int scale = asciiTextWidth(StudioPassword, 3) <= 146 ? 3 : 2;
        const int width = asciiTextWidth(StudioPassword, scale);
        drawAsciiText(p, 101 - width / 2, 109 - (7 * scale) / 2, StudioPassword, ink, scale);
        center(101, 129, guide_text::studioStay, teal);
    } else {
        center(101, 77, guide_text::studioSameWifi, teal);
        center(101, 102, guide_text::studioWifi, ink);
    }
    center(101, 148, guide_text::studioOpen, ink);
    char url[32];
    std::snprintf(url, sizeof(url), "http://%.15s", ip);
    if (drawMiniQrCard(p, url, 194, 28, 100))
        center(244, 146, guide_text::qrScanHint, teal);
    roundedCard(p, 18, 160, 284, 32, 8, mint);
    drawAsciiText(p, (W - asciiTextWidth(url, 2)) / 2, 169, url, ink, 2);
    center(160, 209, guide_text::studioExit, teal);
}

static void drawGuidePage(uint16_t *p, unsigned page, float time, int x,
                          const Scene *scene, float previewReact, int8_t selectedWonder, uint8_t sceneryTab = 0,
                          float previewYaw = 0.0f, float previewPitch = 0.0f, bool previewSpinning = false) {
    if (page == WonderScrapbookPage) { drawWonderScrapbookCard(p, time, x, scene, selectedWonder); return; }
    if (page == CharmShelfPage) { drawCharmShelfCard(p, time, x, scene, sceneryTab); return; }
    if (page == ArchivePage) { drawArchiveCard(p, time, x, scene); return; }
    const int hSlot = hiddenSlotForSpecies(page);
    const bool unlocked = hSlot < 0 || (scene && scene->isUnlocked(page));
    if (unlocked) drawGuideCard(p, page, time, x, scene, previewReact, previewYaw, previewPitch, previewSpinning);
    else drawMysteryCard(p, unsigned(hSlot), time, x, scene, previewReact);
}

static unsigned wrapGuidePage(int page) {
    const int wrapped = (page % GuidePageCount + GuidePageCount) % GuidePageCount;
    return static_cast<unsigned>(wrapped);
}

void drawFishGuide(uint16_t *p, unsigned page, float time, float position,
                   const Scene *scene, float previewReact, int8_t selectedWonder,
                   uint8_t albumCount, bool gridOpen, uint8_t sceneryTab,
                   float previewYaw, float previewPitch, bool previewSpinning) {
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

    // v12.0 / v13.0 / v43.5 22-Fish One-Screen Quick-Jump Grid with Lazy 3D PSRAM Thumbnail Cache (22x40x32 = 55 KiB PSRAM)!
    if (gridOpen) {
        static constexpr int ThumbW = 40, ThumbH = 32;
        static constexpr uint16_t ThumbKey = 0xF81Fu;
        static uint16_t *thumbBuf = nullptr;
        static uint32_t thumbValidMask = 0u;
        if (!thumbBuf) {
            const size_t bytes = size_t(TotalSpeciesCount) * ThumbW * ThumbH * sizeof(uint16_t);
#ifdef ARDUINO
            thumbBuf = static_cast<uint16_t *>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (!thumbBuf) thumbBuf = static_cast<uint16_t *>(heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
#else
            thumbBuf = static_cast<uint16_t *>(std::malloc(bytes));
#endif
        }
        uint8_t idR[32], idG[64], idB[32];
        for (int i = 0; i < 32; ++i) { idR[i] = uint8_t(i); idB[i] = uint8_t(i); }
        for (int i = 0; i < 64; ++i) idG[i] = uint8_t(i);
        // Lazily rasterize any missing unlocked species into the 40x32 3D thumbnail cache (once per boot, ~0.3ms blit thereafter!)
        if (thumbBuf) {
            static constexpr float kThumbScales[TotalSpeciesCount] = {
                0.56f, 0.56f, 0.52f, 0.58f, 0.56f, 0.50f, 0.56f, 0.62f,
                0.44f, 0.48f, 0.46f, 0.48f, 0.56f, 0.56f, 0.44f, 0.52f,
                0.50f, 0.52f, 0.58f, 0.54f, 0.48f, 0.44f
            };
            FishLighting thumbLit{};
            thumbLit.enabled = true;
            thumbLit.depthZ = 0.88f;
            thumbLit.nightAmt = 0.0f;
            thumbLit.rimCol = rgb(255, 250, 224);
            thumbLit.shadeCol = rgb(74, 134, 162);
            thumbLit.fogCol = rgb(184, 232, 240);
            thumbLit.rayLit = 0.36f;
            thumbLit.lightDirX = -0.35f;
            thumbLit.sssCol = rgb(255, 238, 198);
            thumbLit.inkRimCol = rgb(146, 198, 218);
            const uint16_t scratchBase = cream;
            constexpr int cxS = 160, cyS = 120;
            bool renderedAny = false;
            for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
                const int hSlot = hiddenSlotForSpecies(sp);
                const bool unlocked = hSlot < 0 || !scene || scene->isUnlocked(sp);
                if (!unlocked || (thumbValidMask & (1u << sp))) continue;
                renderedAny = true;
                for (int yy = cyS - 28; yy <= cyS + 28; ++yy) {
                    std::fill_n(p + yy * W + (cxS - 32), 65, scratchBase);
                }
                const int cyAdj = (sp == 14) ? (cyS + 1) : (sp == 16) ? (cyS + 2) : cyS;
                drawFish(p, sp, cxS, cyAdj, 1, kThumbScales[sp], 0.35f + float(sp) * 0.25f,
                         false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, idR, idG, idB, nullptr, 0, 0,
                         FishQuirk::None, false, 0.96f, EyeExpr::Normal, 0, 0, 0.0f, false,
                         0.30f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, false,
                         0.0f, 0.0f, 0.0f, false, 0.0f, &thumbLit, 0.0f, 1, 0.16f);
                uint16_t *dst = thumbBuf + size_t(sp) * ThumbW * ThumbH;
                for (int ty = 0; ty < ThumbH; ++ty) {
                    const uint16_t *srcRow = p + (cyS - ThumbH / 2 + ty) * W + (cxS - ThumbW / 2);
                    uint16_t *dstRow = dst + ty * ThumbW;
                    for (int tx = 0; tx < ThumbW; ++tx) {
                        const uint16_t px = srcRow[tx];
                        dstRow[tx] = (px == scratchBase) ? ThumbKey : px;
                    }
                }
                thumbValidMask |= (1u << sp);
            }
            if (renderedAny) {
                std::fill(p, p + W * H, bg);
                rect(p, 0, 0, W, 35, header);
                span(p, 35, 0, W, ink);
                roundedCard(p, 6, 5, 34, 25, 8, ink);
                roundedCard(p, 8, 7, 30, 21, 6, cream);
                chevron(p, 20, 17, -1, ink);
                line(p, 16, 17, 31, 17, ink);
            }
        }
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
                if (thumbBuf && (thumbValidMask & (1u << sp))) {
                    const uint16_t *src = thumbBuf + size_t(sp) * ThumbW * ThumbH;
                    const int ox = tx + 3;
                    const int oy = ty + 3;
                    for (int dy = 0; dy < ThumbH; ++dy) {
                        const int sy = oy + dy;
                        if (sy < 0 || sy >= H) continue;
                        uint16_t *dstRow = p + sy * W + ox;
                        const uint16_t *srcRow = src + dy * ThumbW;
                        for (int dx = 0; dx < ThumbW; ++dx) {
                            const uint16_t px = srcRow[dx];
                            if (px != ThumbKey) dstRow[dx] = px;
                        }
                    }
                } else {
                    drawFish(p, sp, tx + 23, ty + 16, 1, 0.45f, 0.35f,
                             false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, idR, idG, idB);
                }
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
    drawGuidePage(p, left, time, offset, scene, left == page ? previewReact : 0.0f, selectedWonder, sceneryTab,
                  left == page ? previewYaw : 0.0f, left == page ? previewPitch : 0.0f, left == page && previewSpinning);
    if (offset != 0) {
        const unsigned rightPage = wrapGuidePage(rawLeft + 1);
        drawGuidePage(p, rightPage, time, offset + W, scene, rightPage == page ? previewReact : 0.0f, selectedWonder, sceneryTab,
                      rightPage == page ? previewYaw : 0.0f, rightPage == page ? previewPitch : 0.0f, rightPage == page && previewSpinning);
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
    const bool canTapFishHere = (page < TotalSpeciesCount) && (!scene || scene->isUnlocked(page));
    const auto &navHint = canTapFishHere ? guide_text::hint : guide_text::hintBrowse;
    const int totalRowW = int(navHint.w) + 12 + pgW + (page < TotalSpeciesCount ? 10 : 0);
    const int rowStart = (W - totalRowW) / 2;
    drawLabel(p, rowStart, 206, navHint, ink);
    const int pgX = rowStart + int(navHint.w) + 8;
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
        char capBuf[32];
        if (view.meta.year >= 2024 && view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
            snprintf(capBuf, sizeof(capBuf), "%04u.%02u.%02u %s #%u",
                     unsigned(view.meta.year), unsigned(view.meta.month), unsigned(view.meta.day),
                     weekdayShort(view.meta.year, view.meta.month, view.meta.day),
                     unsigned(view.meta.shotNum));
        } else if (view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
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
    if (view.count > 1) {
        // Compact [▶ 轮播] Desk Slideshow toggle right next to Back button (x=56..106, y=5..30) — only when >=2 photos!
        roundedCard(p, 56, 5, 50, 25, 8, ink);
        roundedCard(p, 58, 7, 46, 21, 6, rgb(255, 240, 186));
        triangle(p, {63, 13}, {63, 21}, {69, 17}, ink);
        drawLabel(p, 73, 7 + (21 - int(guide_text::btnSlideshow.h)) / 2, guide_text::btnSlideshow, ink);
    }
    const int titleX = view.count > 1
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

    auto drawAlbumToast = [&]() {
        if (!view.toastActive) return;
        const auto notice = static_cast<Scene::PolaroidTxNotice>(view.toastNotice);
        const guide_text::Label *lbl = &guide_text::bannerDeleteFailed;
        uint16_t dotCol = coral;
        if (notice == Scene::PolaroidTxNotice::SavedOk) { lbl = &guide_text::bannerSnapSaved; dotCol = rgb(255, 206, 92); }
        else if (notice == Scene::PolaroidTxNotice::StorageNotReady) { lbl = &guide_text::bannerStorageNeedInit; dotCol = coral; }
        else if (notice == Scene::PolaroidTxNotice::StorageRecovered) { lbl = &guide_text::bannerStorageReady; dotCol = rgb(104, 214, 178); }
        else if (notice == Scene::PolaroidTxNotice::SaveIndeterminate) { lbl = &guide_text::bannerSnapVerifying; dotCol = rgb(255, 206, 92); }
        else if (notice == Scene::PolaroidTxNotice::AlbumRecovering) { lbl = &guide_text::bannerAlbumRecovering; dotCol = rgb(255, 206, 92); }
        else if (notice == Scene::PolaroidTxNotice::DeletedOk) { lbl = &guide_text::bannerPhotoDeleted; dotCol = rgb(104, 214, 178); }
        else if (notice == Scene::PolaroidTxNotice::DeleteIndeterminate) { lbl = &guide_text::bannerDeleteUncertain; dotCol = rgb(255, 206, 92); }
        else if (notice == Scene::PolaroidTxNotice::SaveFailed) { lbl = &guide_text::bannerSnapSaveFail; dotCol = coral; }
        const int pw = std::min(W - 24, int(lbl->w) + 28);
        const int px = (W - pw) / 2;
        const int py = 40;
        roundedCard(p, px, py, pw, 22, 9, ink);
        roundedCard(p, px + 2, py + 2, pw - 4, 18, 7, cream);
        ellipse(p, px + 11, py + 11, 3, 3, dotCol);
        drawLabel(p, px + 19, py + (22 - int(lbl->h)) / 2, *lbl, ink);
    };

    if (view.count == 0) {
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
        drawAlbumToast();
        return;
    }

    const int cardX = 44, cardY = 38, cardW = 232, cardH = 171;
    roundedCard(p, cardX + 3, cardY + 3, cardW, cardH, 10, rgb(192, 214, 214));
    roundedCard(p, cardX, cardY, cardW, cardH, 10, ink);
    roundedCard(p, cardX + 2, cardY + 2, cardW - 4, cardH - 4, 8, cream);

    const int vx = cardX + 8, vy = cardY + 8, vw = 216, vh = 133;
    rect(p, vx - 1, vy - 1, vw + 2, vh + 2, rgb(198, 212, 216));
    if (view.pixels) {
        for (int dy = 0; dy < vh; ++dy) {
            const int srcY = (dy * H) / vh;
            const uint16_t *srcRow = view.pixels + srcY * W;
            uint16_t *dstRow = p + (vy + dy) * W + vx;
            for (int dx = 0; dx < vw; ++dx) {
                dstRow[dx] = srcRow[(dx * W) / vw];
            }
        }
    } else {
        // Explicit corrupt/unreadable photo placeholder card (never misleads user as an empty album!).
        rect(p, vx, vy, vw, vh, rgb(250, 236, 232));
        const int cx = vx + vw / 2, cy = vy + 42;
        ellipse(p, cx, cy, 17, 17, ink);
        ellipse(p, cx, cy, 15, 15, coral);
        rect(p, cx - 2, cy - 9, 4, 11, cream);
        rect(p, cx - 2, cy + 5, 4, 4, cream);
        drawLabel(p, vx + (vw - int(guide_text::albumBadTitle.w)) / 2, vy + 74, guide_text::albumBadTitle, ink);
        drawLabel(p, vx + (vw - int(guide_text::albumBadHint.w)) / 2, vy + 98, guide_text::albumBadHint, teal);
    }

    const int capY = vy + vh + 11;
    ellipse(p, vx + 4, capY + 2, 2, 2, coral);
    ellipse(p, vx + 8, capY + 2, 2, 2, coral);
    triangle(p, {vx + 2, capY + 3}, {vx + 10, capY + 3}, {vx + 6, capY + 8}, coral);
    char capBuf[32];
    if (view.meta.year >= 2024 && view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
        snprintf(capBuf, sizeof(capBuf), "%04u.%02u.%02u %s #%u",
                 unsigned(view.meta.year), unsigned(view.meta.month), unsigned(view.meta.day),
                 weekdayShort(view.meta.year, view.meta.month, view.meta.day),
                 unsigned(view.meta.shotNum));
    } else if (view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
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
        const int dx = dotStart + i * dotStep + dotStep / 2;
        if (cur) {
            ellipse(p, dx, 215, 4, 3, ink);
            ellipse(p, dx, 215, 3, 2, coral);
        } else {
            ellipse(p, dx, 215, 2, 2, rgb(156, 188, 192));
        }
    }
    drawLabel(p, (W - int(guide_text::albumHint.w)) / 2, 222, guide_text::albumHint, teal);
    drawAlbumToast();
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

    // Tile 3 (Bottom-Left): Sensors & FFat Album/Audio Storage
    drawTile(12, 126, 144, 74, sky, "SENSOR / FFAT");
    snprintf(buf, sizeof(buf), "IMU:%+.1f %+.1f", double(diag.tiltX), double(diag.tiltY));
    drawAsciiText(p, 20, 151, buf, ink, 1);
    const bool galWarn = (diag.corruptPhotos > 0u || diag.indeterminateTx > 0u ||
                          (diag.galleryStateCode[0] &&
                           strcmp(diag.galleryStateCode, "READY") != 0 &&
                           strcmp(diag.galleryStateCode, "EMPTY") != 0));
    if (diag.indeterminateTx > 0u) {
        snprintf(buf, sizeof(buf), "ALB:%u/%d CHECK?",
                 unsigned(diag.albumCount), PolaroidGalleryCap);
    } else if (diag.corruptPhotos > 0u) {
        snprintf(buf, sizeof(buf), "ALB:%u/%d BAD:%u",
                 unsigned(diag.albumCount), PolaroidGalleryCap, unsigned(diag.corruptPhotos));
    } else if (galWarn) {
        snprintf(buf, sizeof(buf), "ALB:%u %s",
                 unsigned(diag.albumCount), diag.galleryStateCode);
    } else {
        snprintf(buf, sizeof(buf), "TP:%s ALB:%u/%d",
                 diag.touchOk ? "OK" : "ERR", unsigned(diag.albumCount), PolaroidGalleryCap);
    }
    drawAsciiText(p, 20, 166, buf, galWarn ? rgb(186, 52, 48) : ink, 1);
    if (diag.ffatTotalKb > 0 && diag.ffatReady) {
        snprintf(buf, sizeof(buf), "FS:%.1f/%.1fM A:%s",
                 double(diag.ffatUsedKb) / 1024.0, double(diag.ffatTotalKb) / 1024.0,
                 diag.audioPackReady ? "OK" : "..");
    } else if (diag.storageStateCode[0]) {
        snprintf(buf, sizeof(buf), "FS:%s", diag.storageStateCode);
    } else {
        snprintf(buf, sizeof(buf), "FS:N/A AUD:--");
    }
    drawAsciiText(p, 20, 181, buf, diag.ffatReady ? teal : rgb(186, 52, 48), 1);

    // Tile 4 (Bottom-Right): MCU, Firmware, Live Perf Breakdown & Reliability
    drawTile(164, 126, 144, 74, gold, "SYSTEM / NET");
    snprintf(buf, sizeof(buf), "S3 %uM %s", unsigned(diag.cpuMhz ? diag.cpuMhz : 240u), FirmwareVersion);
    drawAsciiText(p, 172, 151, buf, ink, 1);
    if (diag.nvsFailCount > 0u) {
        snprintf(buf, sizeof(buf), "WK:%s NVS:E%u",
                 diag.wakePolicyCode[0] ? diag.wakePolicyCode : "BAL",
                 unsigned(diag.nvsFailCount % 1000u));
    } else if (diag.fishTenthsMs > 0u) {
        snprintf(buf, sizeof(buf), "ST:%u.%u SB:%u.%u F:%u",
                 unsigned(diag.stepTenthsMs / 10u), unsigned(diag.stepTenthsMs % 10u),
                 unsigned(diag.seabedTenthsMs / 10u), unsigned(diag.seabedTenthsMs % 10u),
                 unsigned((diag.fishTenthsMs + 5u) / 10u));
    } else {
        snprintf(buf, sizeof(buf), "WK:%s C:%u",
                 diag.wakePolicyCode[0] ? diag.wakePolicyCode : "BAL",
                 unsigned(diag.customAudioCount));
    }
    drawAsciiText(p, 172, 166, buf, diag.nvsFailCount > 0u ? rgb(186, 52, 48) : teal, 1);
    char shortWifi[18]{};
    if (diag.wifiSsid[0]) formatCompactSsid(diag.wifiSsid, 15, shortWifi, sizeof(shortWifi));
    snprintf(buf, sizeof(buf), "WIFI:%s", shortWifi[0] ? shortWifi : "OFFLINE");
    drawAsciiText(p, 172, 181, buf, ink, 1);

    drawLabel(p, (W - int(guide_text::diagHint.w)) / 2, 212, guide_text::diagHint, teal);
}

// v19.0/v42.8 Theme- & Night-Adaptive Silky Crayon Cold-Boot Progress Card (soft eye-care palette at night + favorite tank fish!)
void drawBootProgressScreen(uint16_t *p, float progress, uint8_t stage, const Scene *scene) {
    if (!p) return;
    const float prog = clampf(progress, 0.04f, 1.0f);
    const bool nightBoot = scene && (scene->isNightlightMode() || scene->isQuiet());
    const TankTheme th = scene ? scene->theme() : TankTheme::Sunlit;

    int bgR0 = 186, bgG0 = 238, bgB0 = 244, bgR1 = 152, bgG1 = 222, bgB1 = 232;
    uint16_t ink = rgb(39, 47, 78);
    uint16_t cardShadow = rgb(146, 204, 214);
    uint16_t cardBg = rgb(255, 251, 240);
    uint16_t titleCol = ink;
    uint16_t subCol = rgb(44, 112, 128);
    uint16_t barTrack = rgb(224, 244, 242);
    uint16_t barFill = rgb(86, 206, 174);
    uint16_t barHi = rgb(164, 242, 218);
    uint16_t pearlDot = rgb(248, 126, 94);

    if (nightBoot) {
        bgR0 = 22; bgG0 = 36; bgB0 = 72; bgR1 = 14; bgG1 = 24; bgB1 = 50;
        cardShadow = rgb(14, 22, 46);
        cardBg = rgb(36, 56, 94);
        titleCol = rgb(255, 246, 218);
        subCol = rgb(168, 224, 214);
        barTrack = rgb(26, 42, 74);
        barFill = rgb(110, 198, 192);
        barHi = rgb(186, 240, 232);
        pearlDot = rgb(255, 218, 134);
    } else if (th == TankTheme::Sakura) {
        bgR0 = 252; bgG0 = 222; bgB0 = 232; bgR1 = 234; bgG1 = 194; bgB1 = 216;
        cardShadow = rgb(212, 168, 188);
        subCol = rgb(148, 72, 102);
        barTrack = rgb(250, 234, 240);
        barFill = rgb(244, 138, 166);
        barHi = rgb(255, 198, 214);
        pearlDot = rgb(255, 222, 120);
    } else if (th == TankTheme::Aurora) {
        bgR0 = 42; bgG0 = 78; bgB0 = 114; bgR1 = 30; bgG1 = 58; bgB1 = 96;
        cardShadow = rgb(24, 46, 78);
        cardBg = rgb(240, 250, 255);
        subCol = rgb(44, 118, 136);
        barTrack = rgb(216, 240, 246);
        barFill = rgb(88, 214, 192);
        barHi = rgb(174, 248, 236);
        pearlDot = rgb(134, 210, 252);
    } else if (th == TankTheme::Amber) {
        bgR0 = 248; bgG0 = 224; bgB0 = 186; bgR1 = 228; bgG1 = 192; bgB1 = 148;
        cardShadow = rgb(198, 162, 122);
        subCol = rgb(146, 92, 48);
        barTrack = rgb(246, 234, 214);
        barFill = rgb(240, 158, 86);
        barHi = rgb(255, 212, 152);
        pearlDot = rgb(232, 108, 78);
    }

    for (int y = 0; y < H; ++y) {
        const float f = float(y) / float(H - 1);
        const uint8_t r = uint8_t(float(bgR0) + float(bgR1 - bgR0) * f);
        const uint8_t g = uint8_t(float(bgG0) + float(bgG1 - bgG0) * f);
        const uint8_t b = uint8_t(float(bgB0) + float(bgB1 - bgB0) * f);
        const uint16_t col = rgb(r, g, b);
        std::fill(p + y * W, p + (y + 1) * W, col);
    }
    // Floating translucent pastel bubbles (or gentle starlight dots at night!) in corners
    const int bPos[6][3] = {{26, 36, 7}, {292, 42, 9}, {22, 196, 8}, {294, 198, 6}, {54, 218, 5}, {268, 22, 5}};
    for (int i = 0; i < 6; ++i) {
        if (nightBoot) {
            const uint16_t st = rgb(236, 228, 174);
            rect(p, bPos[i][0] - 1, bPos[i][1], 3, 1, st);
            rect(p, bPos[i][0], bPos[i][1] - 1, 1, 3, st);
        } else {
            blendEllipse(p, bPos[i][0], bPos[i][1], bPos[i][2], bPos[i][2], rgb(255, 255, 255), 5u);
            ellipse(p, bPos[i][0] - bPos[i][2] / 3, bPos[i][1] - bPos[i][2] / 3, 1, 1, rgb(255, 255, 255));
        }
    }

    // Storybook rounded crayon center card
    roundedCard(p, 38, 42, 248, 158, 16, cardShadow);
    roundedCard(p, 34, 38, 252, 158, 16, ink);
    roundedCard(p, 36, 40, 248, 154, 14, cardBg);

    // Header swimmer: showcases the user's favorite/pinned 3D companion when available, else cute mini goldfish!
    const int fx = 152 + int((prog - 0.5f) * 30.0f);
    const int fy = 74;
    if (scene && scene->fishCount() > 0u) {
        // Pick pinned or highest-affection active companion so cold boot immediately greets you with YOUR fish!
        uint8_t heroSp = scene->fish[0].species;
        int bestScore = -1;
        for (unsigned i = 0; i < scene->fishCount(); ++i) {
            const uint8_t sp = scene->fish[i].species;
            if (sp >= TotalSpeciesCount) continue;
            const int sc = int(scene->affectionStars(sp)) * 4 + (scene->isPinned(sp) ? 10 : 0);
            if (sc > bestScore) { bestScore = sc; heroSp = sp; }
        }
        const float heroScale = (heroSp == 20) ? 0.88f
                              : (heroSp == 17 || heroSp == 2 || heroSp == 19) ? 0.96f
                              : 1.08f;
        FishLighting bLit{};
        bLit.enabled = true;
        bLit.depthZ = 0.92f;
        bLit.rayLit = nightBoot ? 0.25f : 0.55f;
        bLit.nightAmt = nightBoot ? 0.40f : 0.0f;
        bLit.lightDirX = -0.35f;
        bLit.rimCol = nightBoot ? rgb(214, 232, 252) : rgb(255, 255, 248);
        bLit.shadeCol = nightBoot ? rgb(38, 56, 94) : rgb(86, 134, 162);
        bLit.fogCol = cardBg;
        bLit.sandBounce = 0.20f;
        bLit.sandBounceCol = cardBg;
        bLit.sssCol = rgb(255, 224, 198);
        bLit.inkRimCol = ink;
        int hatX = fx, hatY = fy - 12;
        bool hatBehind = false;
        drawFish(p, heroSp, fx, fy, 1, heroScale, prog * 5.0f, false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 nullptr, nullptr, nullptr, nullptr, 0, 0, FishQuirk::None, false,
                 0.98f, EyeExpr::Happy, 0, 0, 0.0f, false, 0.35f,
                 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, prog * 3.0f, 0.0f, 0.0f,
                 false, 0.0f, 0.0f, 0.0f, true, 0.0f, &bLit, 0.0f, 1, 0.16f,
                 &hatX, &hatY, &hatBehind);
        if (scene->affectionStars(heroSp) >= 3u && !hatBehind && scene->speciesHat(heroSp) != 4u) {
            drawFishHat(p, hatX, std::max(44, hatY), scene->speciesHat(heroSp),
                        scene->currentHoliday() == HolidayKind::Christmas, false,
                        16u, nullptr, nullptr, nullptr, cardBg, 0u, 0.0f, 0.98f,
                        clampf(heroScale * 0.88f, 0.78f, 1.05f), nightBoot ? 0.30f : 0.0f);
        }
        ellipse(p, fx + 24, fy - 6, 3, 3, ink);
        ellipse(p, fx + 24, fy - 6, 2, 2, rgb(198, 244, 252));
        ellipse(p, fx + 30, fy - 12, 2, 2, rgb(156, 224, 240));
    } else {
        const uint16_t coral = rgb(248, 126, 94);
        const uint16_t coralHi = rgb(255, 188, 152);
        triangle(p, {fx - 13, fy}, {fx - 25, fy - 9}, {fx - 25, fy + 9}, ink);
        triangle(p, {fx - 14, fy}, {fx - 23, fy - 7}, {fx - 23, fy + 7}, coral);
        ellipse(p, fx - 2, fy - 11, 7, 4, ink);
        ellipse(p, fx - 2, fy - 10, 5, 3, coralHi);
        ellipse(p, fx, fy, 15, 11, ink);
        ellipse(p, fx, fy, 13, 9, coral);
        ellipse(p, fx - 1, fy - 3, 9, 4, coralHi);
        ellipse(p, fx + 7, fy - 2, 3, 3, ink);
        p[(fy - 3) * W + (fx + 8)] = rgb(255, 255, 255);
        ellipse(p, fx + 5, fy + 3, 3, 2, rgb(255, 168, 178));
        ellipse(p, fx + 21, fy - 6, 3, 3, ink);
        ellipse(p, fx + 21, fy - 6, 2, 2, rgb(198, 244, 252));
        ellipse(p, fx + 27, fy - 13, 2, 2, rgb(156, 224, 240));
    }

    // Title label ("唤醒小鱼缸中...")
    drawLabel(p, (W - int(guide_text::bootWaking.w)) / 2, 102, guide_text::bootWaking, titleCol);

    // Plump rounded crayon progress bar
    const int bx = 58, by = 126, bw = 204, bh = 20;
    roundedCard(p, bx, by, bw, bh, 10, ink);
    roundedCard(p, bx + 2, by + 2, bw - 4, bh - 4, 8, barTrack);
    const int fillW = std::max(14, int(float(bw - 4) * prog + 0.5f));
    roundedCard(p, bx + 2, by + 2, fillW, bh - 4, 8, barFill);
    if (fillW > 18) {
        roundedCard(p, bx + 6, by + 4, fillW - 8, 5, 2, barHi);
    }
    // Little warm pearl bead riding the progress tip
    const int tipX = std::min(bx + bw - 10, bx + 2 + fillW - 7);
    ellipse(p, tipX, by + bh / 2, 4, 4, cardBg);
    ellipse(p, tipX, by + bh / 2, 2, 2, pearlDot);

    // Stage subtitle + crisp percentage readout
    const auto &sLbl = stage == 0 ? guide_text::bootStep0
                     : stage == 1 ? guide_text::bootStep1 : guide_text::bootStep2;
    char pctBuf[8];
    snprintf(pctBuf, sizeof(pctBuf), "%u%%", unsigned(prog * 100.0f + 0.5f));
    const int pctW = asciiTextWidth(pctBuf, 1);
    const int totalW = int(sLbl.w) + 8 + pctW;
    const int sx = (W - totalW) / 2;
    drawLabel(p, sx, 158, sLbl, subCol);
    drawAsciiText(p, sx + int(sLbl.w) + 8, 161, pctBuf, titleCol, 1);
}

// v43.4 Storybook LCD Wireless A/B OTA Progress Overlay (zero heap allocs, 320x240 RGB565!)
// stage: 0 = receiving/writing firmware, 1 = verifying & finalizing, 2 = success & rebooting, 3 = error/aborted.
void drawOtaProgressOverlay(uint16_t *p, float progress01, uint8_t stage, const char *detail) {
    if (!p) return;
    const float rawProg = std::isfinite(progress01) ? clampf(progress01, 0.0f, 1.0f) : 0.0f;
    const float dispProg = (stage == 2u) ? 1.0f : rawProg;
    const unsigned pct = static_cast<unsigned>(dispProg * 100.0f + 0.5f);

    int bgR0 = 186, bgG0 = 238, bgB0 = 244, bgR1 = 152, bgG1 = 222, bgB1 = 232;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 251, 240);
    uint16_t cardShadow = rgb(146, 204, 214);
    uint16_t headerBg = rgb(206, 242, 246);
    uint16_t badgeBg = rgb(164, 234, 236);
    uint16_t barTrack = rgb(224, 244, 242);
    uint16_t barFill = rgb(78, 204, 168);
    uint16_t barHi = rgb(164, 242, 218);
    uint16_t pearlDot = rgb(248, 126, 94);
    uint16_t detailCol = rgb(44, 112, 128);
    uint16_t footBg = rgb(255, 240, 186);

    if (stage == 1u) {
        bgR0 = 188; bgG0 = 232; bgB0 = 248; bgR1 = 160; bgG1 = 212; bgB1 = 238;
        cardShadow = rgb(148, 196, 218);
        headerBg = rgb(255, 242, 198);
        badgeBg = rgb(255, 214, 112);
        barTrack = rgb(246, 238, 214);
        barFill = rgb(244, 184, 74);
        barHi = rgb(255, 226, 144);
        pearlDot = rgb(64, 164, 186);
        footBg = rgb(255, 240, 186);
    } else if (stage == 2u) {
        bgR0 = 186; bgG0 = 244; bgB0 = 224; bgR1 = 150; bgG1 = 228; bgB1 = 204;
        cardShadow = rgb(142, 206, 188);
        headerBg = rgb(204, 246, 224);
        badgeBg = rgb(104, 216, 154);
        barTrack = rgb(218, 246, 232);
        barFill = rgb(66, 198, 134);
        barHi = rgb(156, 244, 196);
        pearlDot = rgb(255, 216, 96);
        detailCol = rgb(36, 126, 92);
        footBg = rgb(206, 246, 228);
    } else if (stage >= 3u) {
        bgR0 = 248; bgG0 = 220; bgB0 = 214; bgR1 = 234; bgG1 = 194; bgB1 = 188;
        cardShadow = rgb(212, 168, 162);
        headerBg = rgb(255, 224, 216);
        badgeBg = rgb(238, 108, 98);
        barTrack = rgb(248, 230, 226);
        barFill = rgb(232, 98, 92);
        barHi = rgb(252, 168, 160);
        pearlDot = rgb(255, 246, 224);
        detailCol = rgb(168, 52, 48);
        footBg = rgb(255, 226, 218);
    }

    for (int y = 0; y < H; ++y) {
        const float f = float(y) / float(H - 1);
        const uint8_t r = uint8_t(float(bgR0) + float(bgR1 - bgR0) * f);
        const uint8_t g = uint8_t(float(bgG0) + float(bgG1 - bgG0) * f);
        const uint8_t b = uint8_t(float(bgB0) + float(bgB1 - bgB0) * f);
        const uint16_t col = rgb(r, g, b);
        std::fill(p + y * W, p + (y + 1) * W, col);
    }
    const int bPos[6][3] = {{20, 32, 7}, {298, 38, 8}, {18, 202, 7}, {300, 206, 6}, {50, 224, 4}, {272, 18, 4}};
    for (int i = 0; i < 6; ++i) {
        blendEllipse(p, bPos[i][0], bPos[i][1], bPos[i][2], bPos[i][2], rgb(255, 255, 255), 5u);
        ellipse(p, bPos[i][0] - bPos[i][2] / 3, bPos[i][1] - bPos[i][2] / 3, 1, 1, rgb(255, 255, 255));
    }

    // Centered crayon storybook card
    roundedCard(p, 26, 28, 272, 188, 16, cardShadow);
    roundedCard(p, 22, 24, 276, 188, 16, ink);
    roundedCard(p, 24, 26, 272, 184, 14, cream);

    // Top stage header ribbon
    roundedCard(p, 34, 34, 252, 22, 8, headerBg);
    const char *hdrText = (stage == 0u) ? "WIRELESS A/B OTA UPDATE"
                        : (stage == 1u) ? "VERIFYING NEW FIRMWARE"
                        : (stage == 2u) ? "OTA UPDATE COMPLETE"
                                        : "OTA UPDATE FAILED";
    drawAsciiText(p, (W - asciiTextWidth(hdrText, 1)) / 2, 42, hdrText, ink, 1);

    // Center crayon emblem badge (cx=160, cy=80, r=17)
    const int cx = W / 2, cy = 80;
    ellipse(p, cx, cy, 17, 17, ink);
    ellipse(p, cx, cy, 15, 15, badgeBg);
    blendEllipse(p, cx, cy - 8, 9, 3, rgb(255, 255, 252), 6u);
    if (stage == 0u) {
        // Crisp download arrow + wireless wave arcs
        rect(p, cx - 2, cy - 8, 5, 10, ink);
        triangle(p, {cx - 8, cy + 1}, {cx + 8, cy + 1}, {cx, cy + 9}, ink);
        rect(p, cx - 8, cy + 10, 17, 2, ink);
        // Tiny side signal dots
        ellipse(p, cx - 26, cy, 3, 3, ink);
        ellipse(p, cx - 26, cy, 2, 2, barFill);
        ellipse(p, cx + 26, cy, 3, 3, ink);
        ellipse(p, cx + 26, cy, 2, 2, barFill);
    } else if (stage == 1u) {
        // Magnifying shield / verification pulse
        ellipse(p, cx - 1, cy - 1, 8, 8, ink);
        ellipse(p, cx - 1, cy - 1, 5, 5, cream);
        line(p, cx + 4, cy + 4, cx + 9, cy + 9, ink);
        line(p, cx + 5, cy + 4, cx + 10, cy + 9, ink);
        line(p, cx - 4, cy - 1, cx - 1, cy + 2, rgb(44, 152, 118));
        line(p, cx - 1, cy + 2, cx + 3, cy - 4, rgb(44, 152, 118));
    } else if (stage == 2u) {
        // Bold checkmark + celebratory sparkles
        for (int t = -1; t <= 1; ++t) {
            line(p, cx - 8, cy + t, cx - 2, cy + 6 + t, cream);
            line(p, cx - 2, cy + 6 + t, cx + 9, cy - 6 + t, cream);
        }
        const uint16_t star = rgb(255, 206, 72);
        rect(p, cx - 30, cy - 4, 7, 1, star); rect(p, cx - 27, cy - 7, 1, 7, star);
        rect(p, cx + 24, cy - 2, 7, 1, star); rect(p, cx + 27, cy - 5, 1, 7, star);
    } else {
        // Bold cream '!' alert symbol
        rect(p, cx - 2, cy - 9, 5, 11, cream);
        rect(p, cx - 2, cy + 5, 5, 4, cream);
    }

    // Main bold ASCII status / percentage line (scale 2, height 14px)
    char mainBuf[24];
    if (stage == 0u) {
        snprintf(mainBuf, sizeof(mainBuf), "OTA UPDATE %u%%", pct);
    } else if (stage == 1u) {
        snprintf(mainBuf, sizeof(mainBuf), "VERIFYING...");
    } else if (stage == 2u) {
        snprintf(mainBuf, sizeof(mainBuf), "DONE! 100%%");
    } else {
        snprintf(mainBuf, sizeof(mainBuf), "OTA FAILED");
    }
    const int mainScale = asciiTextWidth(mainBuf, 2) <= 252 ? 2 : 1;
    const int mainW = asciiTextWidth(mainBuf, mainScale);
    drawAsciiText(p, (W - mainW) / 2, mainScale == 2 ? 105 : 109, mainBuf, ink, mainScale);

    // Smooth rounded crayon progress bar (x=46..274, y=130..152)
    const int bx = 46, by = 130, bw = 228, bh = 22;
    roundedCard(p, bx, by, bw, bh, 11, ink);
    roundedCard(p, bx + 2, by + 2, bw - 4, bh - 4, 9, barTrack);
    const int innerMax = bw - 4;
    if (dispProg > 0.001f) {
        const int fillW = std::min(innerMax, std::max(14, int(float(innerMax) * dispProg + 0.5f)));
        roundedCard(p, bx + 2, by + 2, fillW, bh - 4, 9, barFill);
        if (fillW > 18) {
            roundedCard(p, bx + 6, by + 4, fillW - 8, 5, 2, barHi);
        }
        if (stage <= 1u) {
            const int tipX = std::min(bx + bw - 10, bx + 2 + fillW - 7);
            ellipse(p, tipX, by + bh / 2, 4, 4, cream);
            ellipse(p, tipX, by + bh / 2, 2, 2, pearlDot);
        }
    }

    // Detail line (KB written, MD5 status, or error code)
    const char *fallbackDetail = (stage == 0u) ? "WRITING FLASH PARTITION..."
                               : (stage == 1u) ? "CHECKING MD5 & IMAGE..."
                               : (stage == 2u) ? "SWITCHING TO NEW SLOT..."
                                               : "OLD FIRMWARE SAFE";
    char detBuf[40];
    std::snprintf(detBuf, sizeof(detBuf), "%.38s", (detail && detail[0]) ? detail : fallbackDetail);
    drawAsciiText(p, (W - asciiTextWidth(detBuf, 1)) / 2, 161, detBuf, detailCol, 1);

    // Bottom safety footer pill
    const char *footText = (stage <= 1u) ? "DO NOT POWER OFF"
                         : (stage == 2u) ? "REBOOTING..."
                                         : "TAP SCREEN OR RETRY";
    const int footW = std::max(156, asciiTextWidth(footText, 1) + 24);
    const int footX = (W - footW) / 2;
    roundedCard(p, footX, 177, footW, 21, 9, ink);
    roundedCard(p, footX + 2, 179, footW - 4, 17, 7, footBg);
    drawAsciiText(p, (W - asciiTextWidth(footText, 1)) / 2, 184, footText, ink, 1);
}

