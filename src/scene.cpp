#include "scene.h"
#include <math.h>
#include <algorithm>
namespace aquarium {
static uint16_t rgb(int r,int g,int b){return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
namespace {
constexpr float HeartLifetime = 1.5f;
constexpr int CaveX = 252, CaveY = 189, CavePorchX = 215;
struct Species {
    uint16_t body, fins, accent;
    uint8_t width, height, pattern;
    float speed;
};
// Goldfish, tang, betta, clownfish, pearl, guppy, puffer, tetra, angelfish.
const Species species[SpeciesCount] = {
    {rgb(255,164,88), rgb(243,111,92), rgb(255,226,160), 15,11,0, 1.0f},
    {rgb(105,187,249), rgb(250,224,106), rgb(58,110,175), 16,10,1, 1.2f},
    {rgb(190,140,231), rgb(104,103,194), rgb(242,174,215), 13, 8,2, .84f},
    {rgb(247,133,94), rgb(200,91,75), rgb(255,246,214), 15,10,3, 1.0f},
    {rgb(250,223,230), rgb(177,157,209), rgb(255,248,244), 12,10,4, .91f},
    {rgb(112,209,180), rgb(248,148,183), rgb(255,208,132), 12, 8,2, 1.3f},
    {rgb(250,217,135), rgb(196,145,89), rgb(141,107,83),  12,12,4, .72f},
    {rgb(104,184,217), rgb(246,141,129), rgb(179,248,241), 14, 6,1, 1.25f},
    {rgb(245,236,185), rgb(145,169,185), rgb(105,129,157), 12,14,3, .80f},
};
}

uint32_t Scene::random() {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return randomState;
}

Scene::Scene(uint32_t seed) : randomState(seed ? seed : 0x1d5a0be5) {
    uint8_t pool[SpeciesCount];
    for (int i = 0; i < SpeciesCount; ++i) pool[i] = i;
    for (int i = SpeciesCount - 1; i > 0; --i) std::swap(pool[i], pool[random() % (i + 1)]);
    for (int i = 0; i < N; ++i) {
        fish[i] = {float(35 + i * 35), float(65 + (i % 3) * 43),
                   float(i % 2 ? -12 - i : 12 + i), float(i * 1.8), 0, .35f, pool[i]};
        fish[i].nextRest = 10 + i * 5 + random() % 7;
    }
}
bool Scene::feed(float x, float y) {
    if (!isfinite(x) || !isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    rippleX = x;
    rippleY = y;
    rippleTime = .45f;
    for (auto &pellet : food) {
        if (pellet.active) continue;
        // Keep taps at the glass or substrate reachable by the fish.
        pellet = {clampf(x, 18, 302), clampf(y, 24, 175), true};
        return true;
    }
    return false;
}
void Scene::setDaylight(float value) {
    if (isfinite(value)) daylightTarget = clampf(value, 0, 1);
}
void Scene::setTilt(float x, float y) {
    if (!isfinite(x) || !isfinite(y)) return;
    tiltX = clampf(x, -0.6f, 0.6f);
    tiltY = clampf(y, -0.6f, 0.6f);
}

void Scene::shake() {
    disturbance = 1;
    sloshVelocity = sloshVelocity > 0 ? -95.0f : 95.0f;
    int reserved = 0;
    for (const auto &f : fish) reserved += f.activity != FishActivity::Swim;
    if (reserved >= CaveCapacity) return;

    // One fish close to the shelter takes cover; the rest remain visible and scatter.
    Fish *nearest = nullptr;
    float best = 115 * 115;
    for (auto &f : fish) {
        if (f.activity != FishActivity::Swim) continue;
        const float dx = f.x - CaveX, dy = f.y - CaveY;
        const float distance = dx * dx + dy * dy;
        if (distance < best) { nearest = &f; best = distance; }
    }
    if (nearest) {
        nearest->activity = FishActivity::EnterCave;
        nearest->hiding = true;
    }
}

void Scene::step(float dt) {
    if (!isfinite(dt) || dt <= 0) return;
    dt = clampf(dt, 0, .1f);
    time += dt;
    daylight += (daylightTarget - daylight) * dt * .75f;
    disturbance = std::max(0.0f, disturbance - dt * .65f);
    // A damped swing around the tilt-driven equilibrium; no camera motion.
    const float targetSlosh = 22 * tiltX;
    sloshVelocity += (44 * (targetSlosh - slosh) - 6 * sloshVelocity) * dt;
    slosh += sloshVelocity * dt;
    rippleTime = std::max(0.0f, rippleTime - dt);
    for (auto &heart : hearts) {
        if (!heart.active) continue;
        heart.age += dt;
        if (heart.age >= HeartLifetime) heart.active = false;
    }
    for (auto &pellet : food) {
        if (!pellet.active) continue;
        pellet.x = clampf(pellet.x + (tiltX * 44 + sloshVelocity * .10f) * dt, 18, 302);
        pellet.y += dt * (13 + tiltY * 18);
        if (pellet.y > 211) pellet.active = false;
    }
    int reserved = 0;
    for (const auto &f : fish) reserved += f.activity != FishActivity::Swim;
    for (int i = 0; i < N; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim && reserved < CaveCapacity && time >= f.nextRest) {
            f.activity = FishActivity::EnterCave;
            f.hiding = false;
            ++reserved;
        }
        if (f.activity == FishActivity::Hidden && time >= f.wakeTime) {
            f.activity = FishActivity::LeaveCave;
        }
        if (f.activity != FishActivity::Swim) {
            if (f.activity != FishActivity::Hidden) {
                const bool entering = f.activity == FishActivity::EnterCave;
                const float dx = (entering ? CaveX : CavePorchX) - f.x;
                const float dy = CaveY - f.y;
                const float length = hypotf(dx, dy);
                const float distance = (f.hiding ? 67 : 42) * dt;
                f.phase += 6 * dt;
                if (length <= distance) {
                    f.x += dx;
                    f.y += dy;
                    if (entering) {
                        f.activity = FishActivity::Hidden;
                        f.wakeTime = time + (f.hiding ? 3 : 10) + random() % 5;
                    } else {
                        f.activity = FishActivity::Swim;
                        f.nextRest = time + 24 + random() % 24;
                        --reserved;
                    }
                } else {
                    f.vx = dx * distance / (length * dt);
                    f.vy = dy * distance / (length * dt);
                    f.x += f.vx * dt;
                    f.y += f.vy * dt;
                }
            }
            continue;
        }
        f.phase += dt * (2.6f + i * .13f + disturbance * 8);
        f.hunger = clampf(f.hunger + dt * .0007f, 0, 1);
        float targetY = 82 + (i % 3) * 40 + 12 * sinf(time * .16f + i) + tiltY * 42;
        Food *nearest = nullptr;
        float best = 90000;
        for (auto &pellet : food) {
            if (!pellet.active) continue;
            const float dx = pellet.x - f.x;
            const float dy = pellet.y - f.y;
            const float distance = dx * dx + dy * dy;
            if (distance < best) {
                best = distance;
                nearest = &pellet;
            }
        }
        const float cruise = (14 + i) * species[f.species].speed;
        float desired = f.vx > 0 ? cruise : -cruise;
        if (disturbance > .05f) {
            desired += (f.x < W / 2 ? -1 : 1) * disturbance * 105;
            targetY += (i % 2 ? -1 : 1) * disturbance * 60;
        } else if (nearest) {
            desired = clampf((nearest->x - f.x) * 3, -40, 40);
            targetY = nearest->y;
            if (best < 100) {
                nearest->active = false;
                ++meals;
                hearts[i] = {clampf(f.x, 11, W - 12), f.y - 13, 0, true};
                f.hunger = clampf(f.hunger - .18f, 0, 1);
            }
        }
        desired += tiltX * (nearest ? 22 : 54) + sloshVelocity * .14f;
        if (f.x < 33 && desired < 0) desired = 16 + i;
        if (f.x > 287 && desired > 0) desired = -16 - i;
        f.vx += (desired - f.vx) * clampf(dt * (1.5f + disturbance * 4), 0, 1);
        f.vy += (clampf((targetY - f.y) * .8f, -32, 32) - f.vy) * clampf(dt * 2, 0, 1);
        f.x = clampf(f.x + f.vx * dt, 18, 302);
        f.y = clampf(f.y + f.vy * dt, 35, 195);
    }
}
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

static void drawHeart(uint16_t *pixels, int cx, int cy, int size, unsigned opacity) {
    // One small original pixel sprite, with a highlight on the upper lobe.
    static constexpr char sprite[7][10] = {
        ".oo...oo.", "o*po.oppo", "opppopppo", ".opppppo.",
        "..opppo..", "...opo...", "....o....",
    };
    const uint16_t colors[] = {rgb(159, 45, 91), rgb(245, 103, 151), rgb(255, 217, 225)};
    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 9; ++col) {
            const char mark = sprite[row][col];
            if (mark == '.') continue;
            const uint16_t color = colors[mark == '*' ? 2 : mark == 'p' ? 1 : 0];
            int x = cx + (col - 4) * size;
            int y = cy + (row - 3) * size;
            if (opacity == 16) {
                rect(pixels, x, y, size, size, color);
                continue;
            }
            for (int py = std::max(0, y); py < std::min(H, y + size); ++py) {
                for (int px = std::max(0, x); px < std::min(W, x + size); ++px) {
                    auto &out = pixels[py * W + px];
                    const unsigned base = out;
                    const unsigned remaining = 16 - opacity;
                    const unsigned red = ((color >> 11) * opacity + (base >> 11) * remaining) >> 4;
                    const unsigned green = (((color >> 5) & 63) * opacity + ((base >> 5) & 63) * remaining) >> 4;
                    const unsigned blue = ((color & 31) * opacity + (base & 31) * remaining) >> 4;
                    out = (red << 11) | (green << 5) | blue;
                }
            }
        }
    }
}

void Scene::draw(uint16_t *p) const {
    if (!p) return;
    const auto sceneColor = [this](int red, int green, int blue) {
        const float night = 1.0f - daylight;
        return rgb(red - static_cast<int>(red * .62f * night),
                   green - static_cast<int>(green * .54f * night),
                   blue - static_cast<int>(blue * .36f * night));
    };
    for (int y = 0; y < H; ++y) {
        if (y > 207) {
            const int shade = (y - 207) / 2;
            span(p, y, 0, W, sceneColor(218 - shade, 204 - shade, 171 - shade));
            continue;
        }
        const int red = 112 - y / 6;
        const int green = 205 - y / 6;
        const int blue = 215 - y / 8;
        span(p, y, 0, W, sceneColor(red, green, blue));
        const uint16_t light = sceneColor(red + 7, green + 7, blue + 7);
        // Preserve the repeating 18-pixel beam without a modulo per pixel.
        for (int x = -(y / 2) % 95; x < W; x += 95) span(p, y, x, x + 18, light);
    }
    for(int i=0;i<20;i++){int x=(i*97+13)%W,y=214+(i*17)%23;ellipse(p,x,y,2+i%4,1+i%2,rgb(185,177,147));}for(int i=0;i<11;i++){int x=i*31+5;int h=24+(i*13)%42;for(int j=0;j<h;j+=3){int sway=(int)((sinf(time*1.1f+j*.07f+i)*.055f+tiltX*.37f+slosh*.006f)*j);ellipse(p,x+sway,207-j,2+(j%8==0),4,rgb(58+i*2,137+i*3,120));}}for(int i=0;i<15;i++){int x=(i*73+17)%W;int y=202-(int)fmodf(time*(6+i%4)+i*31,190);ellipse(p,x+(int)(sinf(time+i)*3),y,2+i%2,3+i%2,rgb(193,234,231));ellipse(p,x-1+(int)(sinf(time+i)*3),y-1,1,1,rgb(237,250,239));}// Corals and shells are drawn behind the fish, above the sand.
for(int k=0;k<3;k++){int cx=28+k*124;uint16_t coral=rgb(207,150+k*8,147+k*5);ellipse(p,cx,207,10,6,coral);for(int b=-1;b<=1;b++){int bx=cx+b*5;rect(p,bx-2,191-(k%2)*5,4,16+(k%2)*5,coral);ellipse(p,bx,191-(k%2)*5,3,3,coral);}}ellipse(p,278,215,8,4,rgb(242,226,193));ellipse(p,278,214,5,2,rgb(254,239,211));
for(auto &v:food){if(v.active)ellipse(p,(int)v.x,(int)v.y,2,2,rgb(205,139,79));}
    const auto rockShade = sceneColor(116, 115, 142);
    const auto rock = sceneColor(157, 151, 174);
    const auto entrance = sceneColor(48, 62, 88);
    ellipse(p, CaveX + 4, CaveY + 19, 37, 8, sceneColor(140, 134, 115));
    ellipse(p, CaveX + 4, CaveY, 34, 22, rockShade);
    ellipse(p, CaveX + 2, CaveY - 3, 31, 19, rock);
    ellipse(p, CaveX + 3, CaveY + 2, 18, 14, rockShade);
    ellipse(p, CaveX, CaveY + 2, 15, 12, entrance);
    ellipse(p, CaveX + 15, CaveY - 16, 8, 3, sceneColor(102, 170, 148));
    ellipse(p, CaveX - 15, CaveY - 17, 9, 3, sceneColor(127, 184, 150));
    ellipse(p, CaveX - 23, CaveY + 13, 9, 6, rock);

    for (int i = 0; i < N; ++i) {
        const auto &f = fish[i];
        if (f.activity == FishActivity::Hidden) {
            // Sleeping fish remain out of sight; a small Z drifts above the cave.
            if (!f.hiding) {
                const int x = CaveX - 5 + i % 3 * 9;
                const int y = CaveY - 27 - int(fmodf(time * 5 + i * 4, 14));
                const auto ink = sceneColor(216, 240, 229);
                line(p, x, y, x + 5, y, ink);
                line(p, x + 5, y, x, y + 5, ink);
                line(p, x, y + 5, x + 5, y + 5, ink);
            }
            continue;
        }
        const auto &style = species[f.species];
        const int x = int(f.x), y = int(f.y);
        const int direction = f.vx >= 0 ? 1 : -1;
        const bool movingThroughCave = f.activity != FishActivity::Swim
                                   && x > CaveX - 30 && abs(y - CaveY) < 14;
        const float size = movingThroughCave ? clampf((CaveX - f.x) / 25, .24f, 1) : 1;
        const int rx = int(style.width * size), ry = int(style.height * size);
        const int tail = int(sinf(f.phase) * 3 * size);
        const int stem = x - direction * rx;
        const int finWidth = std::max(2, int((style.pattern == 2 ? 9 : 6) * size));
        const int finHeight = std::max(1, int((style.pattern == 2 ? 10 : ry * .7f) * size));
        const auto outline = sceneColor(63, 91, 105);
        ellipse(p, stem, y + tail, finWidth + 1, finHeight + 1, outline);
        ellipse(p, stem, y + tail, finWidth, finHeight, style.fins);
        if (style.pattern == 0 || style.pattern == 1) {
            ellipse(p, stem - direction * (finWidth - 1), y + tail,
                    std::max(1, finWidth / 2), std::max(1, finHeight / 3), outline);
        }
        ellipse(p, x, y, rx + 1, ry + 1, outline);
        ellipse(p, x, y - 1, rx, ry, style.body);
        if (size > .55f) {
            if (style.pattern == 3) {
                ellipse(p, x - direction * rx / 3, y - 1, 2, ry - 1, style.accent);
                ellipse(p, x - direction * rx * 2 / 3, y - 1, 2, std::max(1, ry - 3), style.accent);
            } else if (style.pattern == 4) {
                ellipse(p, x - direction * rx / 3, y - 4, 2, 2, style.accent);
                ellipse(p, x - direction * rx / 2, y + 2, 2, 1, style.accent);
            } else {
                ellipse(p, x - direction * rx / 4, y - ry / 2,
                        std::max(1, rx / 3), std::max(1, ry / 4), style.accent);
            }
            ellipse(p, x - direction * rx / 6, y + ry / 2, 3 + rx / 5, 2, style.fins);
        }
        const int eyeX = x + direction * rx / 2, eyeY = y - ry / 4;
        const int eyeRadius = size > .75f ? 3 : 1;
        if (fmodf(time + i * 1.7f, 7.0f) < .16f) {
            rect(p, eyeX - 1, eyeY, 3, 1, outline);
        } else {
            ellipse(p, eyeX, eyeY, eyeRadius, eyeRadius, outline);
            rect(p, eyeX, eyeY - 1, 1, 1, 0xffff);
        }
        if (size > .75f) ellipse(p, eyeX + direction * 2, y + 3, 2, 1, rgb(237,146,142));
    }
    for (const auto &heart : hearts) {
        if (!heart.active) continue;
        const int x = int(heart.x + sinf(heart.age * 5) * 4);
        const int y = std::max(10, int(heart.y - heart.age * 21));
        const auto opacity = static_cast<unsigned>(clampf((HeartLifetime - heart.age) * 32, 0, 16));
        drawHeart(p, x, y, 2, opacity);
        if (heart.age > .15f && heart.age < 1.13f) {
            drawHeart(p, x + 9, y + 7, 1, opacity);
        }
    }

    // Render the water-surface swing as layered highlights. Leave the stable
    // scene untouched until there is motion (and keep the display window fixed).
    if (std::fabs(slosh) > .45f || disturbance > .02f) {
        const uint16_t foam = sceneColor(192, 238, 231);
        const uint16_t crest = sceneColor(139, 219, 223);
        for (int x = 0; x < W; x += 4) {
            const float slope = (1.0f - 2.0f * x / (W - 1)) * slosh;
            const float wave = sinf(x * .058f - time * 9.0f) * disturbance;
            const int y = 13 + static_cast<int>(slope + 3 * wave);
            span(p, y, x, x + 4, foam);
            span(p, y + 3, x, x + 4, crest);
        }
        // Short-lived bubbles rise from the sand when the tank is shaken.
        if (disturbance > .02f) {
            for (int i = 0; i < 14; ++i) {
                const float age = 1 - disturbance;
                const int x = 25 + (i * 71) % 259 + static_cast<int>(slosh);
                const int y = 203 - (i % 4) * 6 - static_cast<int>(age * (49 + i * 2));
                const auto color = age < .7f ? foam : crest;
                ellipse(p, x, y, 1 + i % 3, 2 + i % 3, color);
            }
        }
    }
    // Same screen-space vector used by fish and food. The arrow points to the
    // side that is lower, not along the water surface (which rises on that side).
    const float tiltMagnitude = hypotf(tiltX, tiltY);
    if (tiltMagnitude > .08f) {
        constexpr int cx = 19, cy = 19;
        const float x = tiltX / tiltMagnitude, y = tiltY / tiltMagnitude;
        const int tipX = cx + lroundf(9 * x), tipY = cy + lroundf(9 * y);
        const auto ink = rgb(247, 252, 223);
        ellipse(p, cx, cy, 13, 13, rgb(26, 72, 87));
        line(p, cx - lroundf(6 * x), cy - lroundf(6 * y), tipX, tipY, ink);
        line(p, tipX, tipY, tipX + lroundf(-5 * x + 4 * y), tipY + lroundf(-5 * y - 4 * x), ink);
        line(p, tipX, tipY, tipX + lroundf(-5 * x - 4 * y), tipY + lroundf(-5 * y + 4 * x), ink);
    }
    // A glass ripple confirms the tap even if the food pool is full.
    if (rippleTime > 0) {
        const float radius = 4 + (.45f - rippleTime) * 43;
        const uint16_t color = rgb(239, 251, 233);
        for (int i = 0; i < 24; ++i) {
            const float angle = i * (6.2831853f / 24);
            rect(p, int(rippleX + cosf(angle) * radius),
                 int(rippleY + sinf(angle) * radius), 2, 2, color);
        }
    }
}
}
