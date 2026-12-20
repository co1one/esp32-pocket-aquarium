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
    for (unsigned row = 0; row < label.h; ++row) {
        for (unsigned col = 0; col < label.w; ++col) {
            const unsigned bit = row * label.w + col;
            if (label.bits[bit >> 3] & (128 >> (bit & 7))) {
                const int px = x + int(col), py = y + int(row);
                if (px >= 0 && px < W && py >= 0 && py < H) p[py * W + px] = color;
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
    // Exact zero-sqrtf incremental circle rim tracer (touches only ~56 rim pixels instead of 625!)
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
            for (int dx = rx0; dx <= ox; ++dx) {
                if (cx + dx >= 0 && cx + dx < W) blendPixel(row[cx + dx], rimCol, 13);
                if (dx > 0 && cx - dx >= 0 && cx - dx < W) blendPixel(row[cx - dx], rimCol, 13);
            }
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

static void drawGuideButton(uint16_t *p) {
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
    if (!rows) return;
    for (int r = 0; r < 7; ++r) {
        for (int c = 0; c < 5; ++c) {
            if (rows[r] & (16 >> c)) rect(p, x + c * scale, y + r * scale, scale, scale, color);
        }
    }
}

static int asciiTextWidth(const char *text, int scale = 1) {
    int w = 0;
    for (const char *it = text; *it; ++it) {
        if (*it == ' ') w += 3 * scale;
        else w += ((*it == '.' || *it == ':') ? 4 : (*it == '*' ? 5 : 6)) * scale;
    }
    return w > scale ? w - scale : w;
}

static void drawAsciiText(uint16_t *p, int x, int y, const char *text, uint16_t color, int scale = 2) {
    int cx = x;
    for (const char *it = text; *it; ++it) {
        if (*it == ' ') { cx += 3 * scale; continue; }
        drawAsciiChar(p, cx, y, *it, color, scale);
        cx += ((*it == '.' || *it == ':') ? 4 : (*it == '*' ? 5 : 6)) * scale;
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
        pw = 66;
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
            drawLabel(p, sx, py + (ph - int(guide_text::lblUncalibrated.h)) / 2, guide_text::lblUncalibrated, subCol);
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

static void drawPomodoroPopup(uint16_t *p, const Scene &scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t peach = rgb(255, 214, 194);
    const uint16_t coral = rgb(252, 172, 164);
    const uint16_t mint = rgb(174, 236, 206);
    const uint16_t sky = rgb(188, 234, 244);
    const uint16_t aquaBar = rgb(214, 242, 246);
    const uint16_t tealSub = rgb(44, 112, 128);
    // Cute crayon pointer up to top-center hub pill!
    triangle(p, {152, 33}, {145, 41}, {159, 41}, ink);
    roundedCard(p, 76, 40, 168, 180, 10, ink);
    roundedCard(p, 78, 42, 164, 176, 8, cream);
    triangle(p, {152, 36}, {147, 43}, {157, 43}, cream);

    // Top live status strip: Date + Time + Real Weather & Temperature!
    roundedCard(p, 84, 46, 152, 19, 6, aquaBar);
    const int mins = scene.currentClockMinutes();
    const auto date = scene.calendarDate();
    char dtBuf[24];
    if (mins >= 0 && date.valid()) snprintf(dtBuf, sizeof(dtBuf), "%02u/%02u %02d:%02d", unsigned(date.month), unsigned(date.day), mins / 60, mins % 60);
    else if (mins >= 0) snprintf(dtBuf, sizeof(dtBuf), "%02d:%02d", mins / 60, mins % 60);
    else snprintf(dtBuf, sizeof(dtBuf), "--:--");
    drawAsciiText(p, 90, 52, dtBuf, ink, 1);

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
            const int tW = asciiTextWidth(tBuf, 1);
            int rx = std::max(160, 232 - (iconW + tW));
            if (wk != WeatherKind::Unknown) {
                drawWeatherIcon(p, rx + 4, 55, wk, scene.isQuiet(), aquaBar);
                rx += 11;
            }
            drawAsciiText(p, rx, 52, tBuf, tealSub, 1);
        } else {
            char tBuf[8];
            snprintf(tBuf, sizeof(tBuf), "%d*", int(scene.realTemperatureC()));
            const int tW = asciiTextWidth(tBuf, 1);
            const int rightW = iconW + tW + 3 + int(wxLbl.w);
            int rx = 232 - rightW;
            if (wk != WeatherKind::Unknown) {
                drawWeatherIcon(p, rx + 4, 55, wk, scene.isQuiet(), aquaBar);
                rx += 11;
            }
            drawAsciiText(p, rx, 52, tBuf, tealSub, 1);
            drawLabel(p, rx + tW + 3, 46 + (19 - int(wxLbl.h)) / 2, wxLbl, ink);
        }
    } else {
        drawLabel(p, 232 - int(guide_text::wxUnset.w), 46 + (19 - int(guide_text::wxUnset.h)) / 2,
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
        roundedCard(p, bx, 68, 48, 26, 7, ink);
        roundedCard(p, bx + 2, 70, 44, 22, 5, cols[i]);
        drawLabel(p, bx + 2 + (44 - presets[i]->w) / 2, 70 + (22 - presets[i]->h) / 2, *presets[i], ink);
    }

    // Row 2 (y=100..125): [结束计时] when active OR [泡茶短时 / 番茄专注] mode toggle when idle + [纯净画框 / 退出纯净]
    const bool pureOn = scene.pureView() != PureViewMode::Off;
    const auto &pvLbl = pureOn ? guide_text::btnExitPure : guide_text::btnPureView;
    const bool anyTimerActive = scene.pomodoroActive() || scene.pomodoroInBreak();
    const auto &leftLbl = anyTimerActive ? guide_text::btnStopTimer
                        : (shortM ? guide_text::btnFocusMode : guide_text::btnShortMode);
    const uint16_t leftBg = anyTimerActive ? coral
                          : (shortM ? rgb(196, 238, 242) : rgb(255, 240, 186));
    roundedCard(p, 84, 100, 72, 25, 7, ink);
    roundedCard(p, 86, 102, 68, 21, 5, leftBg);
    drawLabel(p, 86 + (68 - leftLbl.w) / 2, 102 + (21 - leftLbl.h) / 2, leftLbl, ink);
    roundedCard(p, 164, 100, 72, 25, 7, ink);
    roundedCard(p, 166, 102, 68, 21, 5, pureOn ? peach : sky);
    drawLabel(p, 166 + (68 - pvLbl.w) / 2, 102 + (21 - pvLbl.h) / 2, pvLbl, ink);

    // Row 3 (y=131..156): [刷新天气] (left) + [手机配网] (right)
    roundedCard(p, 84, 131, 72, 25, 7, ink);
    roundedCard(p, 86, 133, 68, 21, 5, rgb(186, 232, 248));
    drawLabel(p, 86 + (68 - guide_text::btnRefreshWx.w) / 2, 133 + (21 - guide_text::btnRefreshWx.h) / 2,
              guide_text::btnRefreshWx, ink);
    roundedCard(p, 164, 131, 72, 25, 7, ink);
    roundedCard(p, 166, 133, 68, 21, 5, mint);
    drawLabel(p, 166 + (68 - guide_text::btnWifiPortal.w) / 2, 133 + (21 - guide_text::btnWifiPortal.h) / 2,
              guide_text::btnWifiPortal, ink);

    // Row 4 (y=162..187): [激光逗鱼] (left) + [呼吸放松] (right)
    roundedCard(p, 84, 162, 72, 25, 7, ink);
    roundedCard(p, 86, 164, 68, 21, 5, scene.laserActive() ? coral : rgb(255, 216, 224));
    drawLabel(p, 86 + (68 - guide_text::btnLaser.w) / 2, 164 + (21 - guide_text::btnLaser.h) / 2,
              guide_text::btnLaser, ink);
    roundedCard(p, 164, 162, 72, 25, 7, ink);
    roundedCard(p, 166, 164, 68, 21, 5, scene.breathingActive() ? mint : rgb(218, 226, 252));
    drawLabel(p, 166 + (68 - guide_text::btnBreath.w) / 2, 164 + (21 - guide_text::btnBreath.h) / 2,
              guide_text::btnBreath, ink);

    // Row 5 (y=191..214): One-Tap Instant Polaroid Snap into 12-photo permanent FFat album!
    roundedCard(p, 84, 191, 152, 23, 7, ink);
    roundedCard(p, 86, 193, 148, 19, 5, rgb(255, 238, 184));
    const int snapTotW = 14 + 4 + int(guide_text::btnInstantSnap.w);
    const int snapX = 86 + (148 - snapTotW) / 2;
    roundedCard(p, snapX, 198, 13, 9, 2, ink);
    roundedCard(p, snapX + 1, 199, 11, 7, 1, rgb(186, 234, 246));
    rect(p, snapX + 4, 196, 5, 2, ink);
    ellipse(p, snapX + 6, 202, 2, 2, ink);
    ellipse(p, snapX + 6, 202, 1, 1, cream);
    drawLabel(p, snapX + 17, 193 + (19 - int(guide_text::btnInstantSnap.h)) / 2,
              guide_text::btnInstantSnap, ink);
}

static void drawBrightnessPopup(uint16_t *p, const Scene &scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t card = rgb(255, 250, 236);
    const uint16_t trackBg = rgb(226, 235, 236);
    const uint16_t fill = scene.isQuiet() ? rgb(132, 196, 238) : rgb(255, 212, 104);
    // Small crayon pointer connecting visually up to the brightness button at x=18.
    triangle(p, {18, 34}, {11, 42}, {25, 42}, ink);
    roundedCard(p, 4, 40, 34, 164, 10, ink);
    roundedCard(p, 6, 42, 30, 160, 8, card);
    triangle(p, {18, 37}, {13, 43}, {23, 43}, card);
    // Vertical recessed capsule track (y=50..172, knob travel 54..168).
    const int tx = 15, ty = 50, tw = 12, th = 122;
    roundedCard(p, tx - 1, ty - 1, tw + 2, th + 2, 6, ink);
    roundedCard(p, tx, ty, tw, th, 5, trackBg);
    const float norm = scene.brightnessNormalized();
    const int fillH = std::max(8, int((th - 2) * norm + 0.5f));
    roundedCard(p, tx + 1, ty + th - 1 - fillH, tw - 2, fillH, 4, fill);
    const int knobY = int(168.0f - norm * 114.0f + 0.5f);
    ellipse(p, tx + tw / 2, knobY, 7, 7, ink);
    ellipse(p, tx + tw / 2, knobY, 5, 5, rgb(255, 253, 244));
    // Centered live percentage readout at bottom of popup.
    char buf[8];
    const int len = snprintf(buf, sizeof(buf), "%u%%", unsigned(scene.brightness()));
    const int textW = std::max(0, len * 6 - 1);
    drawAsciiText(p, 6 + (30 - textW) / 2, 184, buf, ink, 1);
}

static void drawVolumePopup(uint16_t *p, const Scene &scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t card = rgb(255, 250, 236);
    const uint16_t trackBg = rgb(226, 235, 236);
    const bool muted = scene.isMuted() || scene.volume() == 0;
    const uint16_t fill = muted ? rgb(198, 210, 214) : rgb(114, 212, 186);
    // Small crayon pointer connecting visually up to the speaker button at x=239.
    triangle(p, {239, 34}, {232, 42}, {246, 42}, ink);
    roundedCard(p, 216, 40, 46, 184, 10, ink);
    roundedCard(p, 218, 42, 42, 180, 8, card);
    triangle(p, {239, 37}, {234, 43}, {244, 43}, card);
    // Vertical volume capsule track (y=48..146, knob travel 52..142).
    const int tx = 233, ty = 48, tw = 12, th = 98;
    roundedCard(p, tx - 1, ty - 1, tw + 2, th + 2, 6, ink);
    roundedCard(p, tx, ty, tw, th, 5, trackBg);
    const float norm = scene.volumeNormalized();
    if (norm > 0.01f) {
        const int fillH = std::max(8, int((th - 2) * norm + 0.5f));
        roundedCard(p, tx + 1, ty + th - 1 - fillH, tw - 2, fillH, 4, fill);
    }
    const int knobY = int(142.0f - norm * 90.0f + 0.5f);
    ellipse(p, tx + tw / 2, knobY, 7, 7, ink);
    ellipse(p, tx + tw / 2, knobY, 5, 5, rgb(255, 253, 244));
    // Centered live volume percentage readout.
    char buf[8];
    const int len = snprintf(buf, sizeof(buf), "%u%%", unsigned(scene.volume()));
    const int textW = std::max(0, len * 6 - 1);
    drawAsciiText(p, 218 + (42 - textW) / 2, 151, buf, muted ? rgb(156, 166, 174) : ink, 1);
    // Dedicated 1-tap Mute / Unmute button!
    const int mx = 239, my = 174;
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
    roundedCard(p, 221, 192, 36, 24, 7, ink);
    roundedCard(p, 223, 194, 32, 20, 5, amFill);
    drawLabel(p, 223 + (32 - int(amLbl.w)) / 2, 194 + (20 - int(amLbl.h)) / 2, amLbl, ink);
    // v16.0 Quick Next-Track button right next to Jukebox pill!
    if (am == AmbientMode::Jukebox) {
        roundedCard(p, 178, 192, 38, 24, 7, ink);
        roundedCard(p, 180, 194, 34, 20, 5, rgb(186, 244, 218));
        drawLabel(p, 180 + (34 - int(guide_text::btnNextTrack.w)) / 2,
                  194 + (20 - int(guide_text::btnNextTrack.h)) / 2, guide_text::btnNextTrack, ink);
    }
}

void drawAquarium(uint16_t *pixels, const Scene &scene, const PowerStatus *power,
                  FishGuide::Popup activePopup, FishGuide::PressedBtn pressedBtn,
                  float pinchCharge, int pinchX, int pinchY, bool pinchActive) {
    scene.draw(pixels, false);
    // Crisp contracting warm-gold scatter-food charge ring (110..340ms), transitioning into gentle pinch-sprinkle shimmer!
    if ((pinchCharge > 0.01f || pinchActive) && activePopup == FishGuide::Popup::None &&
        pinchX >= 8 && pinchX < W - 8 && pinchY >= 34 && pinchY < H - 8) {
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
    }
    // Keep left/right HUD hidden when opening the Pomodoro/PureView popup in Pure Viewing Mode!
    const bool showHud = scene.hudVisible()
        || activePopup == FishGuide::Popup::Brightness
        || activePopup == FishGuide::Popup::Volume;
    if (showHud) {
        drawBrightnessButton(pixels, scene.isQuiet(),
                             activePopup == FishGuide::Popup::Brightness || pressedBtn == FishGuide::PressedBtn::Bright);
        drawBatteryButton(pixels, power, scene.time);
        if (pressedBtn == FishGuide::PressedBtn::Battery) blendEllipse(pixels, 49, 21, 11, 11, rgb(255, 240, 172), 6);
        drawGuideButton(pixels);
        drawQuietButton(pixels, scene.isQuiet());
        if (pressedBtn == FishGuide::PressedBtn::Quiet) blendEllipse(pixels, 270, 21, 11, 11, rgb(255, 246, 206), 6);
        drawMuteButton(pixels, scene.isMuted(), scene.volume(),
                       activePopup == FishGuide::Popup::Volume || pressedBtn == FishGuide::PressedBtn::Sound);
    }
    if (scene.clockPillVisible() || activePopup == FishGuide::Popup::Pomodoro) {
        drawBubbleClock(pixels, scene, activePopup == FishGuide::Popup::Pomodoro,
                        pressedBtn == FishGuide::PressedBtn::Clock);
    }
    scene.drawHearts(pixels);
    if (activePopup == FishGuide::Popup::Brightness) drawBrightnessPopup(pixels, scene);
    else if (activePopup == FishGuide::Popup::Volume) drawVolumePopup(pixels, scene);
    else if (activePopup == FishGuide::Popup::Pomodoro) drawPomodoroPopup(pixels, scene);
    const auto bannerX = [&](int bw) {
        if (activePopup == FishGuide::Popup::Volume) return std::max(4, std::min(210 - bw, (W - bw) / 2));
        if (activePopup == FishGuide::Popup::Brightness) return std::max(46, std::min(W - bw - 4, (W - bw) / 2));
        return std::max(4, (W - bw) / 2);
    };
    const int bannerY = (scene.pureView() == PureViewMode::BigClock && !showHud) ? 10 : 39;
    const bool hideForPomo = (activePopup == FishGuide::Popup::Pomodoro);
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
    } else if (hideForPomo) {
        // Keep the Clock/Pomodoro popup clean and unobstructed by floating scene banners!
    } else if (power && !power->usbPowered && power->batteryPresent && power->percent >= 0 && power->percent <= 12 &&
               fmodf(scene.time, 18.0f) < 7.0f) {
        // v11.0 Critical Low-Battery Urgent Banner (<=12% pure battery!)
        const int bw = guide_text::critBatWarn.w + 18, bh = 24;
        const int bx = bannerX(bw), by = 39;
        const bool blink = (int(scene.time * 4.0f) & 1) == 0;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(198, 42, 48));
        roundedCard(pixels, bx, by, bw, bh, 8, blink ? rgb(255, 224, 218) : rgb(255, 240, 226));
        drawLabel(pixels, bx + 9, by + (bh - guide_text::critBatWarn.h) / 2,
                  guide_text::critBatWarn, rgb(186, 36, 44));
    } else if (power && power->lowBattery && fmodf(scene.time, 30.0f) < 6.0f) {
        const int bw = guide_text::lowBatWarn.w + 18, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 234, 226));
        drawLabel(pixels, bx + 9, by + (bh - guide_text::lowBatWarn.h) / 2,
                  guide_text::lowBatWarn, rgb(186, 56, 54));
    } else if (scene.cacheClearedBannerActive()) {
        const auto &cLbl = guide_text::bannerCacheCleared;
        const int bw = cLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(212, 246, 232));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - cLbl.h) / 2, cLbl, rgb(39, 47, 78));
    } else if (scene.randomizeBannerActive()) {
        const auto &rLbl = guide_text::bannerRandomTank;
        const int bw = rLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - rLbl.h) / 2, rLbl, rgb(39, 47, 78));
    } else if (scene.dailyGoalBannerActive()) {
        const auto &dgLbl = guide_text::dailyGoalDoneBanner;
        const int bw = dgLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 198));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - dgLbl.h) / 2, dgLbl, rgb(39, 47, 78));
    } else if (scene.badgeBannerActive()) {
        const auto &bLbl = guide_text::badgeUnlockBanner;
        const int bw = bLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(196, 134, 34));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 194));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
    } else if (scene.alarmWakeBannerActive()) {
        const auto &wLbl = guide_text::bannerAlarmWake;
        const int bw = wLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(232, 138, 64));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - wLbl.h) / 2, wLbl, rgb(39, 47, 78));
    } else if (scene.hideSeekBannerActive()) {
        const uint8_t hk = scene.hideSeekBannerKind();
        const auto &hLbl = hk == 0 ? guide_text::bannerHideStart
                         : hk == 1 ? guide_text::bannerHideFound
                         : hk == 2 ? guide_text::bannerHideWin : guide_text::bannerHideOver;
        const int bw = hLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, hk == 2 ? rgb(255, 244, 194) : rgb(216, 248, 238));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - hLbl.h) / 2, hLbl, rgb(39, 47, 78));
    } else if (scene.hideSeekActive()) {
        // Compact live Hide-and-Seek score & countdown pill: [★ 捉迷藏 2/4 · 14s]
        char hsTxt[20];
        snprintf(hsTxt, sizeof(hsTxt), "%u/%u %us", unsigned(scene.hideSeekFoundCount()),
                 unsigned(scene.hideSeekTotalCount()), unsigned(ceilf(scene.hideSeekRemainingSec())));
        const int tw = asciiTextWidth(hsTxt, 1);
        const int bw = int(guide_text::lblHideSeek.w) + tw + 30;
        const int bh = 22;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 9, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 7, rgb(255, 248, 224));
        drawStarBadge(pixels, bx + 10, by + 11, true);
        drawLabel(pixels, bx + 19, by + (bh - int(guide_text::lblHideSeek.h)) / 2, guide_text::lblHideSeek, rgb(39, 47, 78));
        drawAsciiText(pixels, bx + 24 + int(guide_text::lblHideSeek.w), by + 7, hsTxt, rgb(44, 112, 128), 1);
    } else if (scene.usbBannerActive()) {
        if (scene.usbBannerIsCharging()) {
            const auto &uLbl = guide_text::bannerUsbCharge;
            const int bw = uLbl.w + 26, bh = 24;
            const int bx = bannerX(bw), by = bannerY;
            roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
            roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 248, 224));
            drawStarBadge(pixels, bx + 11, by + 12, true);
            drawLabel(pixels, bx + 20, by + (bh - uLbl.h) / 2, uLbl, rgb(39, 47, 78));
        } else {
            char estTxt[12];
            const uint16_t em = scene.usbBannerEstMinutes();
            if (em >= 60) snprintf(estTxt, sizeof(estTxt), "~%u.%uh", unsigned(em / 60), unsigned((em % 60) / 6));
            else if (em > 0) snprintf(estTxt, sizeof(estTxt), "~%um", unsigned(em));
            else snprintf(estTxt, sizeof(estTxt), "...");
            const int tw = asciiTextWidth(estTxt, 1);
            const auto &bLbl = guide_text::bannerBatUnplug;
            const int bw = bLbl.w + tw + 24, bh = 24;
            const int bx = bannerX(bw), by = bannerY;
            roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
            roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 206));
            drawLabel(pixels, bx + 9, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
            drawAsciiText(pixels, bx + 13 + int(bLbl.w), by + 8, estTxt, rgb(44, 112, 128), 1);
        }
    } else if (scene.pcNoticeBannerActive()) {
        const auto &pLbl = guide_text::bannerPcNotice;
        const char *tag = scene.pcNoticeTag();
        const int tagW = (tag && tag[0]) ? (asciiTextWidth(tag, 1) + 8) : 0;
        const int bw = std::min(W - 12, int(pLbl.w) + tagW + 26), bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 238, 255));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - pLbl.h) / 2, pLbl, rgb(39, 47, 78));
        if (tag && tag[0] && bx + 24 + int(pLbl.w) + tagW <= bx + bw) {
            drawAsciiText(pixels, bx + 24 + int(pLbl.w), by + 8, tag, rgb(44, 112, 128), 1);
        }
    } else if (scene.jukeBannerActive()) {
        const uint8_t jt = scene.jukeBannerTrack();
        const auto &jLbl = jt == 0 ? guide_text::jukeBanner0
                         : jt == 1 ? guide_text::jukeBanner1
                         : jt == 2 ? guide_text::jukeBanner2
                         : jt == 3 ? guide_text::jukeBannerCustom1
                         : jt == 4 ? guide_text::jukeBannerCustom2
                         : jt == 5 ? guide_text::jukeBannerCustom3 : guide_text::jukeBannerCustom;
        const int bw = jLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 202));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - jLbl.h) / 2, jLbl, rgb(39, 47, 78));
    } else if (scene.ringDiveBannerActive()) {
        const auto &rLbl = guide_text::bannerRingDive;
        const int bw = rLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(214, 248, 240));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - rLbl.h) / 2, rLbl, rgb(39, 47, 78));
    } else if (scene.noseKissBannerActive()) {
        const auto &kLbl = guide_text::bannerNoseKiss;
        const int bw = kLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 232, 236));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - kLbl.h) / 2, kLbl, rgb(39, 47, 78));
    } else if (scene.gentleKnockBannerActive()) {
        const auto &gLbl = guide_text::bannerGentleKnock;
        const int bw = gLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(224, 246, 255));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - gLbl.h) / 2, gLbl, rgb(39, 47, 78));
    } else if (scene.lotusBannerActive()) {
        const auto &lLbl = guide_text::bannerLotusPop;
        const int bw = lLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 232, 242));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - lLbl.h) / 2, lLbl, rgb(39, 47, 78));
    } else if (scene.awayDiaryBannerActive()) {
        const uint8_t ak = scene.awayDiaryType();
        const auto &aLbl = ak == 1 ? guide_text::bannerAwayEgg
                         : ak == 2 ? guide_text::bannerAwayGrowth : guide_text::bannerAwayClean;
        const int bw = aLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 214));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - aLbl.h) / 2, aLbl, rgb(39, 47, 78));
    } else if (scene.ecoBannerActive()) {
        const uint8_t ek = scene.ecoBannerType();
        const auto &eLbl = ek == 1 ? guide_text::bannerEcoBloom
                         : ek == 2 ? guide_text::bannerEcoTrim
                         : ek == 3 ? guide_text::bannerEcoEggLay
                         : ek == 4 ? guide_text::bannerEcoEggHatch
                         : ek == 5 ? guide_text::bannerEcoFryGrad : guide_text::bannerEcoEggCare;
        const uint16_t eBg = ek == 1 ? rgb(255, 238, 242)
                           : ek == 2 ? rgb(212, 248, 220)
                           : ek == 4 ? rgb(255, 244, 198)
                           : ek == 5 ? rgb(255, 234, 194) : rgb(222, 248, 246);
        const int bw = eLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, eBg);
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - eLbl.h) / 2, eLbl, rgb(39, 47, 78));
    } else if (scene.snapSavedBannerActive()) {
        const auto &sLbl = guide_text::bannerSnapSaved;
        const int bw = sLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 204));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - sLbl.h) / 2, sLbl, rgb(39, 47, 78));
    } else if (scene.breakDoneBannerActive()) {
        const auto &bLbl = guide_text::bannerBreakDone;
        const int bw = bLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 248, 226));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
    } else if (scene.focusRewardBannerActive()) {
        const auto &fLbl = guide_text::bannerFocusReward;
        const int bw = fLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(216, 132, 42));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 194));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - fLbl.h) / 2, fLbl, rgb(39, 47, 78));
    } else if (scene.favGreetBannerActive()) {
        const auto &gLbl = guide_text::bannerFavGreet;
        const int bw = gLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 232, 238));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - gLbl.h) / 2, gLbl, rgb(39, 47, 78));
    } else if (scene.pearlMarbleBannerActive()) {
        const auto &pLbl = guide_text::bannerPearlMarble;
        const int bw = pLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(228, 248, 255));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - pLbl.h) / 2, pLbl, rgb(39, 47, 78));
    } else if (scene.chimeConcertBannerActive()) {
        const auto &cLbl = guide_text::bannerChimeConcert;
        const int bw = cLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 236, 246));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - cLbl.h) / 2, cLbl, rgb(39, 47, 78));
    } else if (scene.hourlyParadeBannerActive()) {
        const auto &pLbl = guide_text::bannerParade;
        const int bw = pLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - pLbl.h) / 2, pLbl, rgb(39, 47, 78));
    } else if (scene.currentWaveBannerActive()) {
        const auto &wLbl = guide_text::bannerCurrentWave;
        const int bw = wLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(208, 248, 252));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - wLbl.h) / 2, wLbl, rgb(39, 47, 78));
    } else if (scene.dailyFortuneBannerActive()) {
        static const guide_text::Label *const fortunes[8] = {
            &guide_text::fortune0, &guide_text::fortune1, &guide_text::fortune2, &guide_text::fortune3,
            &guide_text::fortune4, &guide_text::fortune5, &guide_text::fortune6, &guide_text::fortune7,
        };
        const auto &fLbl = *fortunes[scene.dailyFortuneIndex() % 8u];
        const int bw = fLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(176, 98, 72));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 249, 232));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - fLbl.h) / 2, fLbl, rgb(64, 48, 42));
    } else if (scene.paperBoatBannerActive()) {
        const auto &bLbl = guide_text::bannerPaperBoat;
        const int bw = bLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 248, 224));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
    } else if (scene.snailBannerActive()) {
        const auto &sLbl = guide_text::bannerSnailClean;
        const int bw = sLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(212, 248, 232));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - sLbl.h) / 2, sLbl, rgb(39, 47, 78));
    } else if (scene.bestFriendsBannerActive()) {
        const auto &fLbl = guide_text::bannerBestFriends;
        const int bw = fLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 232, 238));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - fLbl.h) / 2, fLbl, rgb(39, 47, 78));
    } else if (scene.airBannerActive()) {
        const uint8_t am = scene.airBannerMode();
        const auto &aLbl = am == 0 ? guide_text::bannerAirOff
                         : am == 1 ? guide_text::bannerAirSoft : guide_text::bannerAirRich;
        const int bw = aLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, am == 0 ? rgb(228, 238, 240) : rgb(206, 246, 250));
        drawStarBadge(pixels, bx + 11, by + 12, am > 0);
        drawLabel(pixels, bx + 20, by + (bh - aLbl.h) / 2, aLbl, rgb(39, 47, 78));
    } else if (scene.studioSyncedBannerActive()) {
        const auto &sLbl = guide_text::studioSyncedBanner;
        const int bw = sLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 246, 226));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - sLbl.h) / 2, sLbl, rgb(39, 47, 78));
    } else if (scene.backupRestoredBannerActive()) {
        const auto &rLbl = guide_text::backupRestoredBanner;
        const int bw = rLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 242, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - rLbl.h) / 2, rLbl, rgb(39, 47, 78));
    } else if (scene.starWishBannerActive()) {
        const auto &wLbl = guide_text::starWishBanner;
        const int bw = wLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 204));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - wLbl.h) / 2, wLbl, rgb(39, 47, 78));
    } else if (scene.chestBannerActive()) {
        const auto &cLbl = guide_text::chestTreasureBanner;
        const int bw = cLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 198));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - cLbl.h) / 2, cLbl, rgb(39, 47, 78));
    } else if (scene.hermitBannerActive()) {
        const auto &hLbl = guide_text::hermitSwapBanner;
        const int bw = hLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 238, 244));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - hLbl.h) / 2, hLbl, rgb(39, 47, 78));
    } else if (scene.sandTreasureBannerActive()) {
        const auto &tLbl = guide_text::sandTreasureBanner;
        const int bw = tLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - tLbl.h) / 2, tLbl, rgb(44, 112, 128));
    } else if (scene.luckyPearlBannerActive()) {
        const auto &pLbl = scene.luckyPearlKind() == 0 ? guide_text::pearlFortune0
                         : scene.luckyPearlKind() == 1 ? guide_text::pearlFortune1
                         : scene.luckyPearlKind() == 2 ? guide_text::pearlFortune2 : guide_text::pearlFortune3;
        const int bw = pLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 242, 246));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - pLbl.h) / 2, pLbl, rgb(39, 47, 78));
    } else if (scene.hydrateDoneBannerActive()) {
        const int bw = guide_text::hydrateDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 244, 250));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::hydrateDone.h) / 2, guide_text::hydrateDone, rgb(39, 47, 78));
    } else if (scene.shortTimerDoneBannerActive()) {
        const int bw = guide_text::shortTimerDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::shortTimerDone.h) / 2, guide_text::shortTimerDone, rgb(39, 47, 78));
    } else if (scene.pomodoroDoneBannerActive()) {
        const int bw = guide_text::pomoDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 240, 224));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::pomoDone.h) / 2, guide_text::pomoDone, rgb(39, 47, 78));
    } else if (scene.musicBannerActive()) {
        const int bw = guide_text::musicDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 214));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::musicDone.h) / 2, guide_text::musicDone, rgb(39, 47, 78));
    } else if (scene.mistCleanBannerActive()) {
        const int bw = guide_text::mistClean.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(216, 248, 242));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::mistClean.h) / 2, guide_text::mistClean, rgb(39, 47, 78));
    } else if (scene.discoveryBannerActive()) {
        const int bw = guide_text::badgeNew.w + 24, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 248, 218));
        drawStarBadge(pixels, bx + 10, by + 12, true);
        drawLabel(pixels, bx + 18, by + (bh - guide_text::badgeNew.h) / 2, guide_text::badgeNew, rgb(39, 47, 78));
    } else if (scene.activeSyncBanner() != SyncBanner::None) {
        const auto sb = scene.activeSyncBanner();
        const auto &lbl = sb == SyncBanner::SyncOk ? guide_text::syncOkBanner
                        : sb == SyncBanner::NeedWifi ? guide_text::syncNeedWifi : guide_text::syncFailBanner;
        const uint16_t bgCol = sb == SyncBanner::SyncOk ? rgb(210, 246, 224) : rgb(255, 236, 218);
        const int bw = lbl.w + 22, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, bgCol);
        drawLabel(pixels, bx + 11, by + (bh - lbl.h) / 2, lbl, rgb(39, 47, 78));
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
        const int bw = gLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        const uint16_t gBg = (gk == 7 || gk == 8) ? rgb(255, 238, 224)
                           : (gk == 5 || gk == 6 || gk == 9) ? rgb(228, 246, 254) : rgb(255, 250, 234);
        roundedCard(pixels, bx, by, bw, bh, 8, gBg);
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - gLbl.h) / 2, gLbl, rgb(39, 47, 78));
    }
}

void drawSettingsMenu(uint16_t *p, const Scene &scene, const PowerStatus &power,
                      uint8_t tab, int editClockMin,
                      uint8_t clearConfirmStage, float clearConfirmFrac) {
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
        drawLabel(p, tx + (tw - lbl.w) / 2, 7 + (21 - lbl.h) / 2, lbl, active ? ink : cream);
    };
    drawTab(58, 79, guide_text::tabBasic, tab == 0);
    drawTab(143, 79, guide_text::tabClock, tab == 1);
    drawTab(228, 80, guide_text::tabMore, tab == 2);

    const auto drawRow = [&](int y, const guide_text::Label &name, const guide_text::Label &val, uint16_t pillCol) {
        drawLabel(p, 24, y + 1, name, ink);
        roundedCard(p, 210, y, 84, 19, 7, ink);
        roundedCard(p, 212, y + 2, 80, 15, 5, pillCol);
        drawLabel(p, 212 + (80 - val.w) / 2, y + 2 + (15 - val.h) / 2, val, ink);
    };

    if (tab == 0) {
        // Card 1: Battery Voltage, Estimated Percentage & Power Source (with USB charging animation!)
        roundedCard(p, 10, 41, 300, 82, 12, ink);
        roundedCard(p, 12, 43, 296, 78, 10, aqua);

        const int gx = 204, gy = 54, gw = 84, gh = 34;
        roundedCard(p, gx, gy, gw, gh, 7, ink);
        roundedCard(p, gx + gw - 1, gy + 10, 7, 14, 3, ink);
        roundedCard(p, gx + 3, gy + 3, gw - 6, gh - 6, 5, cream);
        const int pct = power.percent >= 0 ? int(power.percent) : 0;
        const bool charging = power.usbPowered && power.batteryPresent && pct < 99;
        const uint16_t barCol = power.lowBattery ? coral : pct <= 35 ? rgb(248, 200, 96) : rgb(116, 214, 162);
        if (power.batteryPresent && pct > 0) {
            const int fillW = std::max(6, (gw - 10) * pct / 100);
            roundedCard(p, gx + 5, gy + 5, fillW, gh - 10, 4, barCol);
            if (charging && fillW >= 12) {
                const int waveX = gx + 5 + int(fmodf(scene.time * 42.0f, float(fillW - 6)));
                roundedCard(p, waveX, gy + 6, 6, gh - 12, 2, rgb(186, 248, 212));
            }
        }
        char pctText[12];
        if (power.batteryPresent && power.percent >= 0) snprintf(pctText, sizeof(pctText), "%d%%", pct);
        else snprintf(pctText, sizeof(pctText), "--%%");
        // Under the right battery gauge, show practical remaining-runtime estimate (pure battery) or USB FULL/CHG!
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
        drawAsciiText(p, gx + (gw - rw) / 2, gy + 43, runText, power.lowBattery ? coral : tealSub, 1);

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
            const int ex = 96 + int(srcLbl.w) + 6;
            const int ew = int(guide_text::ecoSaveBadge.w) + 10;
            if (ex + ew < 200) {
                roundedCard(p, ex, 98, ew, 17, 6, ink);
                roundedCard(p, ex + 1, 99, ew - 2, 15, 5, mint);
                drawLabel(p, ex + 5, 99 + (15 - int(guide_text::ecoSaveBadge.h)) / 2, guide_text::ecoSaveBadge, ink);
            }
        }

        // Card 2 (Tab 0 鱼缸声画): 背景+套装 / 背景声景 / 纯净观赏 / 安静模式!
        roundedCard(p, 10, 126, 300, 93, 12, ink);
        roundedCard(p, 12, 128, 296, 89, 10, cream);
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
        drawRow(194, guide_text::lblQuiet, scene.isQuiet() ? guide_text::optOn : guide_text::optOff,
                scene.isQuiet() ? mint : rgb(228, 236, 236));
    } else if (tab == 1) {
        // Tab 1 (时间电源): Clock Calibration Card + Time/Sleep/Mist Settings!
        roundedCard(p, 10, 41, 300, 82, 12, ink);
        roundedCard(p, 12, 43, 296, 78, 10, aqua);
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
        // 4 generous tactile - / + buttons for Hours & Minutes!
        const auto drawStepBtn = [&](int bx, const char *sym, uint16_t fillCol) {
            roundedCard(p, bx, 86, 50, 26, 8, ink);
            roundedCard(p, bx + 2, 88, 46, 22, 6, fillCol);
            drawAsciiText(p, bx + 20, 92, sym, ink, 2);
        };
        drawStepBtn(26, "-", cream);
        drawStepBtn(84, "+", cream);
        drawStepBtn(178, "-", cream);
        drawStepBtn(236, "+", cream);
        drawAsciiText(p, 149, 95, ":", tealSub, 2);

        // Card 2 (4 crisp 2-column symmetric rows):
        // Row 0: 护眼调光 + 昼夜跟随 | Row 1: 整点报时 + 气泡时钟
        // Row 2: 日出闹钟 + 自动息屏 | Row 3: 玻璃水雾 + 喝水提醒
        roundedCard(p, 10, 126, 300, 93, 12, ink);
        roundedCard(p, 12, 128, 296, 89, 10, cream);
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

        // Card 2: Soft Cache Reset with 3-stage anti-misclick confirmation & shrinking timeout bar!
        const bool armed1 = clearConfirmStage == 1;
        const bool armed2 = clearConfirmStage >= 2;
        const uint16_t cardBorder = armed2 ? rgb(212, 46, 46) : armed1 ? rgb(218, 132, 34) : ink;
        const uint16_t cardBg = armed2 ? rgb(255, 232, 230) : armed1 ? rgb(255, 244, 220) : cream;
        roundedCard(p, 10, 131, 300, 88, 12, cardBorder);
        roundedCard(p, 12, 133, 296, 84, 10, cardBg);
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

    // Bottom cozy hint.
    drawLabel(p, (W - guide_text::settingsHint.w) / 2, 222, guide_text::settingsHint, tealSub);
}

void drawShutdownAnimation(uint16_t *p, float progress, float time, const Scene *scene) {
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
    ellipse(p, 74, 70, 14, 14, moonCol);
    ellipse(p, 81, 65, 11, 11, cardBg);

    // Adorable smiling sleeping Coral Puffer (species 13) gently bobbing inside!
    uint8_t rMap[32], gMap[64], bMap[32];
    for (int i = 0; i < 32; ++i) { rMap[i] = uint8_t(i * fade + .5f); bMap[i] = uint8_t(i * fade + .5f); }
    for (int i = 0; i < 64; ++i) gMap[i] = uint8_t(i * fade + .5f);
    const int bob = int(sinf(time * 2.5f) * 3.0f);
    drawFish(p, 13, W / 2, 92 + bob, 1, 1.55f, time * 1.8f, false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             rMap, gMap, bMap);

    // Floating dreamy z Z above the sleeping puffer.
    for (int z = 0; z < 2; ++z) {
        const float cyc = fmodf(progress * 1.4f + z * 0.45f, 1.0f);
        const int zx = W / 2 + 24 + z * 14 + int(sinf(cyc * 6.28f) * 3.0f);
        const int zy = 76 - int(cyc * 26.0f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - cyc) * 16.0f * fade, 0.0f, 16.0f));
        drawSleepZ(p, zx, zy, z == 1, a, 0.3f);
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
                          const Scene *scene, float previewReact) {
    const auto *card = guide_text::cards[page];
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t aquaBg = rgb(174, 228, 238);
    const uint16_t aquaGlow = rgb(214, 245, 248);
    const uint16_t paper = rgb(255, 250, 236);
    const uint16_t tealSub = rgb(44, 112, 128);
    const bool inTank = scene && scene->isInTank(page);
    const uint8_t stars = scene ? scene->affectionStars(page) : 0;

    // Thick dark-navy crayon framed aqua showcase card (spacious y=38..136 for clearly labeled rows!).
    roundedCard(p, x + 10, 38, 300, 98, 12, ink);
    roundedCard(p, x + 12, 40, 296, 94, 10, aquaBg);
    ellipse(p, x + 236, 87, 58, 36, aquaGlow);
    for (int i = 0; i < 6; ++i) {
        const int bubbleX = x + 174 + i * 22;
        const int by = 124 - int(fmodf(time * 7 + i * 11, 68));
        drawBubble(p, bubbleX, by, 2 + (i % 2), 0.0f);
    }
    const float puffPreview = (isPuffer(page) && previewReact > 0.0f)
        ? clampf(previewReact * 0.9f, 0.0f, 1.0f) : 0.0f;
    const float hopPreview = previewReact > 1.15f ? (1.6f - previewReact) / 0.45f : 0.0f;
    const int prevY = 88 + int(sinf(time * 2.2f) * 2.5f);
    drawFish(p, page, x + 236, prevY, 1, 1.44f,
             time * (previewReact > 0 ? 6.5f : 3.0f), false, puffPreview,
             previewReact > 0 ? previewReact + 1.0f : 0.0f, 0.0f, 0.0f, hopPreview);
    if (stars >= 3 && scene) {
        const int hatOff = int(fish_sprites::sprites[page].displayHeight * 0.72f) + 5;
        drawFishHat(p, x + 236, std::max(44, prevY - hatOff), scene->speciesHat(page),
                    scene->currentHoliday() == HolidayKind::Christmas);
    }
    // Custom pet nickname ribbon tag neatly centered under the preview fish when assigned from Phone Studio 2.0!
    if (scene) {
        if (const auto *nick = scene->fishNicknameForSpecies(page)) {
            const int tw = nick->width > 0 ? int(nick->width) : asciiTextWidth(nick->asciiFallback, 1);
            const int nw = std::max(40, std::min(96, tw + 10));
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

    // Top-right [在缸中] stamp badge (shows golden pin-star when marked as Permanent Resident!).
    const bool pinned = scene && scene->isPinned(page);
    if (inTank) {
        const int starExtra = pinned ? 12 : 0;
        const int bw = guide_text::badgeInTank.w + 10 + starExtra;
        const int bx = x + 302 - bw;
        roundedCard(p, bx, 43, bw, 17, 6, ink);
        roundedCard(p, bx + 1, 44, bw - 2, 15, 5, pinned ? rgb(255, 232, 146) : rgb(172, 236, 202));
        if (pinned) drawStarBadge(p, bx + 8, 51, true);
        drawLabel(p, bx + 5 + starExtra, 44 + (15 - guide_text::badgeInTank.h) / 2, guide_text::badgeInTank, ink);
    }

    drawLabel(p, x + 22, 40, card[0], ink);
    drawLabel(p, x + 22, 65, card[1], tealSub);

    // Row 3: Explicit '亲密' label + 3 affection stars + v20.0 sleek 2px pastel progress bar underneath!
    drawLabel(p, x + 22, 81, guide_text::lblAffection, tealSub);
    for (int s = 0; s < 3; ++s) {
        drawStarBadge(p, x + 54 + s * 14, 88, s < stars);
    }
    if (scene && page < TotalSpeciesCount) {
        const uint8_t aff = scene->affection[page];
        const int barX = x + 49, barY = 95, barW = 40;
        const int fillW = std::min(barW, (int(aff) * barW + 74) / 75);
        rect(p, barX, barY, barW, 2, rgb(142, 202, 214));
        if (fillW > 0) {
            const uint16_t fCol = stars >= 3 ? rgb(255, 216, 86) : rgb(244, 168, 72);
            rect(p, barX, barY, fillW, 2, fCol);
            if (stars >= 3) p[barY * W + barX + fillW - 1] = rgb(255, 252, 226);
        }
    }
    if (stars >= 3) {
        const uint8_t hStyle = scene ? scene->speciesHat(page) : 0;
        const auto &hLbl = hStyle == 1 ? guide_text::hatBow
                         : hStyle == 2 ? guide_text::hatPirate
                         : hStyle == 3 ? guide_text::hatSprout
                         : hStyle == 4 ? guide_text::hatNone : guide_text::hatCrown;
        const uint16_t hFill = hStyle == 1 ? rgb(255, 214, 232)
                             : hStyle == 2 ? rgb(214, 224, 246)
                             : hStyle == 3 ? rgb(198, 242, 198)
                             : hStyle == 4 ? rgb(232, 238, 240) : rgb(255, 234, 156);
        roundedCard(p, x + 96, 79, 66, 17, 7, ink);
        roundedCard(p, x + 98, 80, 62, 15, 5, hFill);
        drawFishHat(p, x + 108, 88, hStyle, scene && scene->currentHoliday() == HolidayKind::Christmas);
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
    roundedCard(p, x + 10, 140, 300, 62, 11, ink);
    roundedCard(p, x + 12, 142, 296, 58, 9, paper);
    drawLabel(p, x + 24, 146, card[2], ink);
    drawLabel(p, x + 24, 168, card[3], ink);
    if (inTank && scene) {
        const uint8_t mc = scene->speciesMoodCode(page);
        const auto &mLbl = mc == 7 ? guide_text::moodParade
                         : mc == 6 ? guide_text::moodGlassPeek
                         : mc == 5 ? guide_text::moodHiding
                         : mc == 4 ? guide_text::moodSunbathe
                         : mc == 3 ? guide_text::moodBestie
                         : mc == 2 ? guide_text::moodSleepy
                         : mc == 1 ? guide_text::moodHungry : guide_text::moodHappyFull;
        const uint16_t mBg = mc == 6 ? rgb(255, 224, 236)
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
        // v16.0 Parent Egg-Guardian live incubation badge cleanly nestled in open bottom-right of fish preview card!
        if (scene->eggClutchActive() && scene->eggClutchSpecies() == page) {
            char pctBuf[8];
            const int pct = std::max(1, std::min(99, int(scene->eggIncubationProgress() * 100.0f + 0.5f)));
            snprintf(pctBuf, sizeof(pctBuf), "%d%%", pct);
            const auto &egLbl = guide_text::eggGuardLabel;
            const int ew = int(egLbl.w) + asciiTextWidth(pctBuf, 1) + 14;
            const int ex = x + 300 - ew;
            roundedCard(p, ex - 1, 113, ew + 2, 16, 6, rgb(196, 134, 34));
            roundedCard(p, ex, 114, ew, 14, 5, rgb(255, 244, 200));
            drawLabel(p, ex + 5, 114 + (14 - int(egLbl.h)) / 2, egLbl, rgb(168, 92, 24));
            drawAsciiText(p, ex + 8 + int(egLbl.w), 118, pctBuf, ink, 1);
        }
    }
}

static void drawMysteryCard(uint16_t *p, unsigned hiddenIndex, float time, int x, const Scene *scene) {
    const unsigned idx = hiddenIndex < HiddenSpeciesCount ? hiddenIndex : 0;
    const auto *card = guide_text::mysteryCards[idx];
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t sky = rgb(104, 132, 176);
    const uint16_t halo = rgb(128, 156, 200);
    const uint16_t shadow = rgb(78, 102, 146);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t starCol = rgb(255, 240, 178);

    roundedCard(p, x + 10, 40, 300, 94, 12, ink);
    roundedCard(p, x + 12, 42, 296, 90, 10, sky);
    ellipse(p, x + 228, 86, 52, 36, halo);
    for (int s = 0; s < 5; ++s) {
        const int sx = x + 174 + s * 26;
        const int sy = 56 + (s % 3) * 24 + int(sinf(time * 2.0f + s) * 2.0f);
        rect(p, sx - 1, sy, 3, 1, starCol);
        rect(p, sx, sy - 1, 1, 3, starCol);
    }
    ellipse(p, x + 228, 88, 25, 15, shadow);
    triangle(p, {x + 202, 88}, {x + 190, 78}, {x + 190, 98}, shadow);
    drawLabel(p, x + 228 - guide_text::mysteryMark.w / 2, 58, guide_text::mysteryMark, cream);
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
            l1 = &guide_text::progFeed;   snprintf(v1, sizeof(v1), "%u/5", std::min<unsigned>(5, scene->meals));
            l2 = &guide_text::progPet;    snprintf(v2, sizeof(v2), "%u/4", std::min<unsigned>(4, scene->pets));
        } else if (idx == 2) {
            l1 = &guide_text::progFocus;  snprintf(v1, sizeof(v1), "%u/1", std::min<unsigned>(1, scene->focusSessions));
            l2 = &guide_text::progCall;   snprintf(v2, sizeof(v2), "%u/3", std::min<unsigned>(3, scene->photoCalls));
        } else {
            l1 = &guide_text::progAurora; snprintf(v1, sizeof(v1), "%us", std::min<unsigned>(12, unsigned(scene->auroraVisitSeconds())));
            l2 = &guide_text::progNightPop; snprintf(v2, sizeof(v2), "%u/2", std::min<unsigned>(2, scene->nightBubblePopCount()));
        }
        roundedCard(p, x + 18, 99, 152, 23, 8, ink);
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

static void drawCharmShelfCard(uint16_t *p, float time, int x, const Scene *scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t mint = rgb(168, 236, 206);
    const uint16_t dimBg = rgb(224, 234, 236);
    const uint16_t tealSub = rgb(44, 112, 128);
    const uint16_t dimInk = rgb(124, 146, 156);
    const uint8_t eq = scene ? scene->equippedCharm : 0;

    roundedCard(p, x + 10, 40, 300, 163, 12, ink);
    roundedCard(p, x + 12, 42, 296, 159, 10, cream);
    drawLabel(p, x + 20, 48, guide_text::charmTip, tealSub);
    // Top-right [不摆放] quick clear pill
    roundedCard(p, x + 224, 45, 76, 22, 8, ink);
    roundedCard(p, x + 226, 47, 72, 18, 6, eq == 0 ? mint : rgb(236, 242, 242));
    drawLabel(p, x + 226 + (72 - guide_text::charmNone.w) / 2,
              47 + (18 - guide_text::charmNone.h) / 2, guide_text::charmNone, ink);

    const guide_text::Label *names[SeabedCharmCount] = {
        &guide_text::charmStar, &guide_text::charmShell,
        &guide_text::charmClover, &guide_text::charmBottle,
    };
    const guide_text::Label *locks[SeabedCharmCount] = {
        &guide_text::charmLock0, &guide_text::charmLock1,
        &guide_text::charmLock2, &guide_text::charmLock3,
    };
    for (int i = 0; i < SeabedCharmCount; ++i) {
        const bool unlocked = scene && scene->isCharmUnlocked(uint8_t(i));
        const bool active = eq == uint8_t(i + 1);
        const int col = i % 2, row = i / 2;
        const int bx = x + 18 + col * 146;
        const int by = 78 + row * 56;
        roundedCard(p, bx, by, 136, 48, 10, active ? rgb(46, 146, 124) : ink);
        roundedCard(p, bx + 2, by + 2, 132, 44, 8, active ? mint : unlocked ? rgb(214, 244, 246) : dimBg);
        // Mini charm preview on left half of each shelf card!
        const int icx = bx + 26, icy = by + 24;
        ellipse(p, icx, icy, 15, 15, active ? rgb(240, 255, 246) : cream);
        if (unlocked) {
            if (i < 3) drawBottleCharm(p, icx, icy, uint8_t(i), 16, 2);
            else drawWonderSprite(p, wonder_sprites::bottle, icx, icy, false, 16, 0, 0, 0, 0, 0);
        } else {
            drawQuestionMark(p, icx, icy);
        }
        drawLabel(p, bx + 47, by + 8, *names[i], unlocked ? ink : dimInk);
        if (!unlocked) {
            // Accurate real per-charm unlock condition!
            drawLabel(p, bx + 47, by + 26, *locks[i], dimInk);
        } else if (active) {
            drawStarBadge(p, bx + 53, by + 32, true);
            drawLabel(p, bx + 62, by + 26, guide_text::charmPlaced, rgb(28, 114, 92));
        } else {
            drawLabel(p, bx + 47, by + 26, guide_text::charmTapPut, tealSub);
        }
    }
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
                if (dm > 0 && d == 6) p[(fBaseY - bh + 1) * W + bxBar + 1] = rgb(255, 222, 176);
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

    // Compact live Weather/Date + Wi-Fi/Tank Status bar (y=111..145, height 34px)
    const int wy = 111;
    roundedCard(p, x + 18, wy, 282, 34, 7, ink);
    roundedCard(p, x + 20, wy + 2, 278, 30, 5, rgb(206, 240, 248));
    drawLabel(p, x + 26, wy + 2, guide_text::archWeather, tealSub);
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
        drawLabel(p, afterT, wy + 2, wLbl, ink);
        if (scene->needsUmbrellaToday() && afterT + int(wLbl.w) + int(guide_text::badgeUmbrella.w) + 10 < x + 240) {
            const int ux = afterT + int(wLbl.w) + 5;
            roundedCard(p, ux, wy + 2, int(guide_text::badgeUmbrella.w) + 8, 14, 4, rgb(174, 214, 248));
            drawLabel(p, ux + 4, wy + 2 + (14 - int(guide_text::badgeUmbrella.h)) / 2, guide_text::badgeUmbrella, ink);
        }
    } else {
        drawLabel(p, x + 84, wy + 2, guide_text::archNoWeather, rgb(118, 146, 156));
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
        roundedCard(p, x + 276, wy + 2, 18, 14, 4, sBg);
        drawLabel(p, x + 276 + (18 - int(sLbl.w)) / 2, wy + 2 + (14 - int(sLbl.h)) / 2, sLbl, ink);
    }
    span(p, wy + 17, x + 26, x + 292, rgb(166, 214, 224));
    drawLabel(p, x + 26, wy + 19, guide_text::archNet, tealSub);
    const char *ssid = scene ? scene->networkSsid() : "";
    if (ssid && ssid[0]) {
        char netBuf[24];
        char shortSsid[11]{};
        for (int k = 0; k < 10 && ssid[k]; ++k) shortSsid[k] = ssid[k];
        const int sm = scene->lastSyncMinutes();
        if (sm >= 0) snprintf(netBuf, sizeof(netBuf), "%s %02d:%02d", shortSsid, sm / 60, sm % 60);
        else snprintf(netBuf, sizeof(netBuf), "%s", shortSsid);
        drawAsciiText(p, x + 56, wy + 22, netBuf, ink, 1);
    } else {
        drawLabel(p, x + 56, wy + 19, guide_text::archUnsetWifi, rgb(118, 146, 156));
    }
    if (scene) {
        const bool hungry = scene->tankHasHungryFish();
        const auto &stLbl = hungry ? guide_text::archHungry : guide_text::archCozy;
        const uint16_t stCol = hungry ? rgb(198, 76, 68) : rgb(38, 128, 108);
        const int rx = x + 290 - stLbl.w;
        drawLabel(p, rx, wy + 19, stLbl, stCol);
        if (scene->crownedFishCount() > 0 && !hungry) {
            drawStarBadge(p, rx - 10, wy + 25, true);
        }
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
        if (lit) p[(my + 11) * W + bx + 7] = rgb(255, 254, 242);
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

void drawPhoneStudioOverlay(uint16_t *p, float time, const char *urlText, const char *apHint) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t aqua = rgb(206, 242, 246);
    const uint16_t mint = rgb(194, 242, 216);
    const uint16_t teal = rgb(44, 112, 128);
    roundedCard(p, 10, 26, 300, 188, 14, ink);
    roundedCard(p, 12, 28, 296, 184, 12, cream);
    const bool hasLiveIp = urlText && urlText[0] >= '0' && urlText[0] <= '9';
    if (!hasLiveIp) {
        // Connecting spinner layout (centered)
        const int phase = int(time * 3.0f) % 3;
        ellipse(p, W / 2, 58, 3, 3, rgb(64, 168, 186));
        for (int r = 1; r <= 2; ++r) {
            const uint16_t arcCol = (phase >= r) ? rgb(78, 184, 198) : rgb(204, 224, 228);
            const int rad = r * 6;
            for (int a = -4; a <= 4; ++a) {
                const float ang = -1.5708f + a * 0.19f;
                const int ax = W / 2 + int(cosf(ang) * rad);
                const int ay = 58 + int(sinf(ang) * rad);
                if (ax >= 0 && ax < W && ay >= 0 && ay < H) p[ay * W + ax] = arcCol;
            }
        }
        drawLabel(p, (W - int(guide_text::studioTitle.w)) / 2, 72, guide_text::studioTitle, ink);
        roundedCard(p, 54, 108, 212, 28, 8, mint);
        if (urlText && urlText[0]) {
            const int uw = asciiTextWidth(urlText, 2);
            drawAsciiText(p, (W - uw) / 2, 115, urlText, ink, 2);
        }
        if (apHint && apHint[0]) {
            drawAsciiText(p, (W - asciiTextWidth(apHint, 1)) / 2, 148, apHint, teal, 1);
        }
        drawLabel(p, (W - int(guide_text::studioExit.w)) / 2, 178, guide_text::studioExit, teal);
        return;
    }

    // Left column (x=18..182): Title, live IP pill, AP/LAN hint, and exit prompt
    const int lcx = 100;
    const int phase = int(time * 3.0f) % 3;
    ellipse(p, lcx, 50, 3, 3, rgb(64, 168, 186));
    for (int r = 1; r <= 2; ++r) {
        const uint16_t arcCol = (phase >= r) ? rgb(78, 184, 198) : rgb(204, 224, 228);
        const int rad = r * 6;
        for (int a = -4; a <= 4; ++a) {
            const float ang = -1.5708f + a * 0.19f;
            const int ax = lcx + int(cosf(ang) * rad);
            const int ay = 50 + int(sinf(ang) * rad);
            if (ax >= 0 && ax < W && ay >= 0 && ay < H) p[ay * W + ax] = arcCol;
        }
    }
    drawLabel(p, lcx - int(guide_text::studioTitle.w) / 2, 58, guide_text::studioTitle, ink);
    roundedCard(p, 18, 90, 164, 26, 8, mint);
    {
        const int sc = asciiTextWidth(urlText, 2) <= 152 ? 2 : 1;
        const int uw = asciiTextWidth(urlText, sc);
        drawAsciiText(p, 18 + (164 - uw) / 2, 90 + (26 - 7 * sc) / 2, urlText, ink, sc);
    }
    roundedCard(p, 18, 122, 164, 24, 8, aqua);
    if (apHint && apHint[0]) {
        // Trim cleanly if long AP hint string exceeds 25 chars
        char shortHint[28];
        std::snprintf(shortHint, sizeof(shortHint), "%.25s", apHint);
        const int aw = asciiTextWidth(shortHint, 1);
        drawAsciiText(p, 18 + std::max(4, (164 - aw) / 2), 131, shortHint, ink, 1);
    }
    drawLabel(p, lcx - int(guide_text::studioExit.w) / 2, 174, guide_text::studioExit, teal);

    // Right column (x=194..294): Real Scannable ISO-18004 QR Code for http://<IP> !
    char qrUrl[48];
    std::snprintf(qrUrl, sizeof(qrUrl), "http://%.36s", urlText);
    drawMiniQrCard(p, qrUrl, 194, 48, 100);
    drawLabel(p, 194 + (100 - int(guide_text::qrScanHint.w)) / 2, 158, guide_text::qrScanHint, teal);
}

static void drawGuidePage(uint16_t *p, unsigned page, float time, int x,
                          const Scene *scene, float previewReact, int8_t selectedWonder) {
    if (page == WonderScrapbookPage) { drawWonderScrapbookCard(p, time, x, scene, selectedWonder); return; }
    if (page == CharmShelfPage) { drawCharmShelfCard(p, time, x, scene); return; }
    if (page == ArchivePage) { drawArchiveCard(p, time, x, scene); return; }
    const int hSlot = hiddenSlotForSpecies(page);
    const bool unlocked = hSlot < 0 || (scene && scene->isUnlocked(page));
    if (unlocked) drawGuideCard(p, page, time, x, scene, previewReact);
    else drawMysteryCard(p, unsigned(hSlot), time, x, scene);
}

static unsigned wrapGuidePage(int page) {
    const int wrapped = (page % GuidePageCount + GuidePageCount) % GuidePageCount;
    return static_cast<unsigned>(wrapped);
}

void drawFishGuide(uint16_t *p, unsigned page, float time, float position,
                   const Scene *scene, float previewReact, int8_t selectedWonder,
                   uint8_t albumCount, bool gridOpen) {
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

    // v12.0 / v13.0 22-Fish One-Screen Quick-Jump Grid (6 cols x 4 rows + live collection progress pill!)
    if (gridOpen) {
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
        uint8_t idR[32], idG[64], idB[32];
        for (int i = 0; i < 32; ++i) { idR[i] = uint8_t(i); idB[i] = uint8_t(i); }
        for (int i = 0; i < 64; ++i) idG[i] = uint8_t(i);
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
                drawFish(p, sp, tx + 23, ty + 16, 1, 0.42f, time * 2.2f + float(sp) * 0.45f,
                         false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, idR, idG, idB);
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
    drawGuidePage(p, left, time, offset, scene, left == page ? previewReact : 0.0f, selectedWonder);
    if (offset != 0) {
        const unsigned rightPage = wrapGuidePage(rawLeft + 1);
        drawGuidePage(p, rightPage, time, offset + W, scene, rightPage == page ? previewReact : 0.0f, selectedWonder);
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
    const int totalRowW = int(guide_text::hint.w) + 12 + pgW + (page < TotalSpeciesCount ? 10 : 0);
    const int rowStart = (W - totalRowW) / 2;
    drawLabel(p, rowStart, 206, guide_text::hint, ink);
    const int pgX = rowStart + int(guide_text::hint.w) + 8;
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
        char capBuf[28];
        if (view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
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
    if (view.count > 0) {
        // Compact [▶ 轮播] Desk Slideshow toggle right next to Back button (x=56..106, y=5..30)!
        roundedCard(p, 56, 5, 50, 25, 8, ink);
        roundedCard(p, 58, 7, 46, 21, 6, rgb(255, 240, 186));
        triangle(p, {63, 13}, {63, 21}, {69, 17}, ink);
        drawLabel(p, 73, 7 + (21 - int(guide_text::btnSlideshow.h)) / 2, guide_text::btnSlideshow, ink);
    }
    const int titleX = view.count > 0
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

    if (view.count == 0 || !view.pixels) {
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
        return;
    }

    const int cardX = 44, cardY = 38, cardW = 232, cardH = 171;
    roundedCard(p, cardX + 3, cardY + 3, cardW, cardH, 10, rgb(192, 214, 214));
    roundedCard(p, cardX, cardY, cardW, cardH, 10, ink);
    roundedCard(p, cardX + 2, cardY + 2, cardW - 4, cardH - 4, 8, cream);

    const int vx = cardX + 8, vy = cardY + 8, vw = 216, vh = 133;
    rect(p, vx - 1, vy - 1, vw + 2, vh + 2, rgb(198, 212, 216));
    for (int dy = 0; dy < vh; ++dy) {
        const int srcY = (dy * H) / vh;
        const uint16_t *srcRow = view.pixels + srcY * W;
        uint16_t *dstRow = p + (vy + dy) * W + vx;
        for (int dx = 0; dx < vw; ++dx) {
            dstRow[dx] = srcRow[(dx * W) / vw];
        }
    }

    const int capY = vy + vh + 11;
    ellipse(p, vx + 4, capY + 2, 2, 2, coral);
    ellipse(p, vx + 8, capY + 2, 2, 2, coral);
    triangle(p, {vx + 2, capY + 3}, {vx + 10, capY + 3}, {vx + 6, capY + 8}, coral);
    char capBuf[28];
    if (view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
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
        ellipse(p, dotStart + i * dotStep + dotStep / 2, 215, cur ? 3 : 2, 2, cur ? coral : rgb(156, 188, 192));
    }
    drawLabel(p, (W - int(guide_text::albumHint.w)) / 2, 222, guide_text::albumHint, teal);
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
    snprintf(buf, sizeof(buf), "TP:%s ALB:%u/%d",
             diag.touchOk ? "OK" : "ERR", unsigned(diag.albumCount), PolaroidGalleryCap);
    drawAsciiText(p, 20, 166, buf, ink, 1);
    if (diag.ffatTotalKb > 0) {
        snprintf(buf, sizeof(buf), "FS:%.1f/%.1fM A:%s",
                 double(diag.ffatUsedKb) / 1024.0, double(diag.ffatTotalKb) / 1024.0,
                 diag.audioPackReady ? "OK" : "..");
    } else {
        snprintf(buf, sizeof(buf), "FS:N/A AUD:--");
    }
    drawAsciiText(p, 20, 181, buf, teal, 1);

    // Tile 4 (Bottom-Right): MCU & Wireless
    drawTile(164, 126, 144, 74, gold, "SYSTEM / NET");
    snprintf(buf, sizeof(buf), "ESP32-S3 240M");
    drawAsciiText(p, 174, 151, buf, ink, 1);
    snprintf(buf, sizeof(buf), "FW:V20.0 C:%u", unsigned(diag.customAudioCount));
    drawAsciiText(p, 174, 166, buf, teal, 1);
    snprintf(buf, sizeof(buf), "WIFI:%.12s", diag.wifiSsid[0] ? diag.wifiSsid : "OFFLINE");
    drawAsciiText(p, 174, 181, buf, ink, 1);

    drawLabel(p, (W - int(guide_text::diagHint.w)) / 2, 212, guide_text::diagHint, teal);
}

// v19.0 Silky Crayon Cold-Boot Progress Card (shown immediately after LCD_Init so cold power-on feels alive!)
void drawBootProgressScreen(uint16_t *p, float progress, uint8_t stage) {
    if (!p) return;
    const float prog = clampf(progress, 0.04f, 1.0f);
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 251, 240);
    const uint16_t teal = rgb(44, 112, 128);
    const uint16_t coral = rgb(248, 126, 94);
    const uint16_t coralHi = rgb(255, 188, 152);
    const uint16_t mintFill = rgb(86, 206, 174);
    const uint16_t mintHi = rgb(164, 242, 218);

    // Gentle pastel ocean-to-mint backdrop
    for (int y = 0; y < H; ++y) {
        const float f = float(y) / float(H - 1);
        const uint8_t r = uint8_t(186.0f + (152.0f - 186.0f) * f);
        const uint8_t g = uint8_t(238.0f + (222.0f - 238.0f) * f);
        const uint8_t b = uint8_t(244.0f + (232.0f - 244.0f) * f);
        const uint16_t col = rgb(r, g, b);
        std::fill(p + y * W, p + (y + 1) * W, col);
    }
    // Floating translucent pastel bubbles in corners
    const int bPos[6][3] = {{26, 36, 7}, {292, 42, 9}, {22, 196, 8}, {294, 198, 6}, {54, 218, 5}, {268, 22, 5}};
    for (int i = 0; i < 6; ++i) {
        blendEllipse(p, bPos[i][0], bPos[i][1], bPos[i][2], bPos[i][2], rgb(255, 255, 255), 5u);
        ellipse(p, bPos[i][0] - bPos[i][2] / 3, bPos[i][1] - bPos[i][2] / 3, 1, 1, rgb(255, 255, 255));
    }

    // Storybook rounded crayon center card
    roundedCard(p, 38, 42, 248, 158, 16, rgb(146, 204, 214));
    roundedCard(p, 34, 38, 252, 158, 16, ink);
    roundedCard(p, 36, 40, 248, 154, 14, cream);

    // Adorable mini crayon goldfish swimming playfully across the header!
    const int fx = 148 + int((prog - 0.5f) * 28.0f);
    const int fy = 78;
    // Fluttering tail fin
    triangle(p, {fx - 13, fy}, {fx - 25, fy - 9}, {fx - 25, fy + 9}, ink);
    triangle(p, {fx - 14, fy}, {fx - 23, fy - 7}, {fx - 23, fy + 7}, coral);
    // Dorsal crest
    ellipse(p, fx - 2, fy - 11, 7, 4, ink);
    ellipse(p, fx - 2, fy - 10, 5, 3, coralHi);
    // Plump oval goldfish body
    ellipse(p, fx, fy, 15, 11, ink);
    ellipse(p, fx, fy, 13, 9, coral);
    ellipse(p, fx - 1, fy - 3, 9, 4, coralHi);
    // Cute sparkly eye & rosy cheek
    ellipse(p, fx + 7, fy - 2, 3, 3, ink);
    p[(fy - 3) * W + (fx + 8)] = rgb(255, 255, 255);
    ellipse(p, fx + 5, fy + 3, 3, 2, rgb(255, 168, 178));
    // Two rising bubbles ahead of the little goldfish
    ellipse(p, fx + 21, fy - 6, 3, 3, ink);
    ellipse(p, fx + 21, fy - 6, 2, 2, rgb(198, 244, 252));
    ellipse(p, fx + 27, fy - 13, 2, 2, rgb(156, 224, 240));

    // Title label ("唤醒小鱼缸中...")
    drawLabel(p, (W - int(guide_text::bootWaking.w)) / 2, 102, guide_text::bootWaking, ink);

    // Plump rounded crayon progress bar
    const int bx = 58, by = 126, bw = 204, bh = 20;
    roundedCard(p, bx, by, bw, bh, 10, ink);
    roundedCard(p, bx + 2, by + 2, bw - 4, bh - 4, 8, rgb(224, 244, 242));
    const int fillW = std::max(14, int(float(bw - 4) * prog + 0.5f));
    roundedCard(p, bx + 2, by + 2, fillW, bh - 4, 8, mintFill);
    if (fillW > 18) {
        roundedCard(p, bx + 6, by + 4, fillW - 8, 5, 2, mintHi);
    }
    // Little warm pearl bead riding the progress tip
    const int tipX = std::min(bx + bw - 10, bx + 2 + fillW - 7);
    ellipse(p, tipX, by + bh / 2, 4, 4, cream);
    ellipse(p, tipX, by + bh / 2, 2, 2, coral);

    // Stage subtitle + crisp percentage readout
    const auto &sLbl = stage == 0 ? guide_text::bootStep0
                     : stage == 1 ? guide_text::bootStep1 : guide_text::bootStep2;
    char pctBuf[8];
    snprintf(pctBuf, sizeof(pctBuf), "%u%%", unsigned(prog * 100.0f + 0.5f));
    const int pctW = asciiTextWidth(pctBuf, 1);
    const int totalW = int(sLbl.w) + 8 + pctW;
    const int sx = (W - totalW) / 2;
    drawLabel(p, sx, 158, sLbl, teal);
    drawAsciiText(p, sx + int(sLbl.w) + 8, 161, pctBuf, ink, 1);
}

