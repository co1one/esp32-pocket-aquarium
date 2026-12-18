#include <SDL.h>
#include "../src/scene.h"
#include "../src/fish_guide.h"
#include "../src/grass_drag.h"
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
    aquarium::AquariumDragGesture dragGesture;
    std::vector<uint16_t> pixels(aquarium::W * aquarium::H);
    bool running = true, paused = false, night = false;
    Uint64 last = SDL_GetPerformanceCounter();
    int frames = 0;
    bool mouseHeld = false;
    aquarium::TouchPoint mouse{};
    using Action = aquarium::FishGuide::Action;
    const auto touch = [&](const aquarium::TouchPoint *point) {
        if (dragGesture.sample(scene, point, !guide.opened())) return;
        const Action action = guide.sample(point, SDL_GetTicks());
        const auto position = guide.feedingPoint();
        if (action == Action::Single && !scene.interactFish(position.x, position.y))
            scene.feed(position.x, position.y);
        else if (action == Action::Pinch) scene.scatterFood(position.x, position.y);
        else if (action == Action::ToggleQuiet) scene.setQuiet(!scene.isQuiet());
    };
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) running = false;
            if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                mouseHeld = true;
                mouse = {event.button.x, event.button.y};
                touch(&mouse);
            } else if (event.type == SDL_MOUSEMOTION && mouseHeld) {
                mouse = {event.motion.x, event.motion.y};
                touch(&mouse);
            } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT &&
                       mouseHeld) {
                mouseHeld = false;
                for (int i = 0; i < 3; ++i) touch(nullptr);
            } else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST &&
                       mouseHeld) {
                mouseHeld = false;
                guide.cancel();
                dragGesture.cancel(scene);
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
                case SDLK_k: if (!guide.opened()) scene.setQuiet(!scene.isQuiet()); break;
                case SDLK_n:
                    night = !night;
                    scene.setDaylight(night ? 0 : 1);
                    break;
            }
        }

        if (mouseHeld) touch(&mouse);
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
            aquarium::drawAquarium(pixels.data(), scene);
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
