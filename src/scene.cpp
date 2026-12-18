#include "scene.h"
#include <math.h>
#include <algorithm>
namespace aquarium {
static uint16_t rgb(int r,int g,int b){return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
Scene::Scene(){const uint16_t colors[]={0xfd2c,0xff38,0x85dd,0xed7a,0xbdd9,0xfe54};for(int i=0;i<N;i++)fish[i]={float(35+i*47),float(65+(i%3)*43),float(i%2?-12-i:12+i),float(i*1.8),0,0.35f,colors[i]};}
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
    for (auto &pellet : food) {
        if (!pellet.active) continue;
        pellet.x = clampf(pellet.x + (tiltX * 44 + sloshVelocity * .10f) * dt, 18, 302);
        pellet.y += dt * (13 + tiltY * 18);
        if (pellet.y > 211) pellet.active = false;
    }
    for (int i = 0; i < N; ++i) {
        auto &f = fish[i];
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
        float desired = f.vx > 0 ? 14 + i : -(14 + i);
        if (disturbance > .05f) {
            desired += (f.x < W / 2 ? -1 : 1) * disturbance * 105;
            targetY += (i % 2 ? -1 : 1) * disturbance * 60;
        } else if (nearest) {
            desired = clampf((nearest->x - f.x) * 3, -40, 40);
            targetY = nearest->y;
            if (best < 100) {
                nearest->active = false;
                ++meals;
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
for(int i=0;i<N;i++){const auto &f=fish[i];int x=(int)f.x,y=(int)f.y,dir=f.vx>=0?1:-1;int tail=(int)(sinf(f.phase)*3);uint16_t outline=rgb(67,104,111);ellipse(p,x-dir*15,y+tail,8,8,outline);ellipse(p,x-dir*16,y+tail,6,6,f.color);int rx=14+(i%3), ry=9+((i+1)%3);ellipse(p,x,y,rx+1,ry+1,outline);ellipse(p,x,y-1,rx,ry,f.color);if(i==1||i==4){ellipse(p,x-dir*4,y-2,3,ry-3,rgb(246,230,190));}if(i==2||i==5){ellipse(p,x-dir*3,y-3,2,2,rgb(235,231,206));ellipse(p,x+dir*1,y+2,2,2,rgb(235,231,206));}ellipse(p,x-dir*3,y+6,6,4,rgb(247,207,171));ellipse(p,x-dir*2,y-8,6,4,f.color);if(fmodf(time+i*1.7f,7.0f)<.16f){rect(p,x+dir*8-2,y-3,4,1,outline);}else{ellipse(p,x+dir*8,y-3,3,3,outline);ellipse(p,x+dir*9,y-4,1,1,0xffff);}ellipse(p,x+dir*10,y+3,2,1,rgb(237,146,142));} // fish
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
        constexpr int cx = W - 19, cy = 19;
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
