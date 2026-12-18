#include <SDL.h>
#include "../src/scene.h"
#include "../src/fish_guide.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

int main(int argc, char **argv) {
    const bool smokeTest = argc > 1 && std::strcmp(argv[1], "--smoke-test") == 0;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window *window = SDL_CreateWindow(
        "Pocket Aquarium — Click: feed/book | Arrows: tilt/page | M: shake | N: night",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 720,
        smokeTest ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE) : nullptr;
    SDL_Texture *texture = renderer ? SDL_CreateTexture(
        renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, aquarium::W, aquarium::H)
        : nullptr;
    if (!texture) {
        std::fprintf(stderr, "SDL display: %s\n", SDL_GetError());
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_RenderSetLogicalSize(renderer, aquarium::W, aquarium::H);

    aquarium::Scene scene(smokeTest ? 1 : static_cast<uint32_t>(SDL_GetPerformanceCounter()));
    aquarium::FishGuide guide;
    std::vector<uint16_t> pixels(aquarium::W * aquarium::H);
    bool running = true, paused = false, night = false;
    Uint64 last = SDL_GetPerformanceCounter();
    int frames = 0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) running = false;
            if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP ||
                (event.type == SDL_MOUSEMOTION && (event.motion.state & SDL_BUTTON_LMASK))) {
                if (event.type == SDL_MOUSEBUTTONUP) {
                    const aquarium::TouchPoint point{event.button.x, event.button.y};
                    guide.sample(&point);
                    for (int i = 0; i < 3; ++i) guide.sample(nullptr);
                } else {
                    const aquarium::TouchPoint point{
                        event.type == SDL_MOUSEMOTION ? event.motion.x : event.button.x,
                        event.type == SDL_MOUSEMOTION ? event.motion.y : event.button.y};
                    if (guide.sample(&point)) scene.feed(point.x, point.y);
                }
            }
            if (event.type != SDL_KEYDOWN || event.key.repeat) continue;
            switch (event.key.keysym.sym) {
                case SDLK_ESCAPE:
                    if (guide.opened()) guide.close(); else running = false;
                    break;
                case SDLK_LEFT: if (guide.opened()) guide.next(-1); break;
                case SDLK_RIGHT: if (guide.opened()) guide.next(1); break;
                case SDLK_SPACE: paused = !paused; break;
                case SDLK_m: scene.shake(); break;
                case SDLK_n:
                    night = !night;
                    scene.setDaylight(night ? 0 : 1);
                    break;
            }
        }

        const Uint8 *keys = SDL_GetKeyboardState(nullptr);
        if (guide.opened()) scene.setTilt(0, 0);
        else scene.setTilt(.5f * (keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]),
                      .5f * (keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP]));
        const Uint64 now = SDL_GetPerformanceCounter();
        const float elapsed = float(now - last) / SDL_GetPerformanceFrequency();
        last = now;
        guide.step(std::min(elapsed, .1f));
        if (!paused) scene.step(std::min(elapsed, .1f));
        if (guide.opened()) {
            aquarium::drawFishGuide(pixels.data(), guide.page(), scene.time, guide.position());
        } else {
            scene.draw(pixels.data());
            aquarium::drawGuideButton(pixels.data());
        }

        SDL_UpdateTexture(texture, nullptr, pixels.data(), aquarium::W * sizeof(uint16_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
        if (smokeTest && ++frames == 3) running = false;
        SDL_Delay(16);
    }
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
