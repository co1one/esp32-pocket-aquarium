#include <SDL.h>
#include "sim_input.h"
#include "../src/park.h"
#include <cerrno>
#include <ctime>
#include <sys/stat.h>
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
        "Pocket Aquarium — Click: feed/book | A: park | Arrows: tilt/page | M: shake | N: night",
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
    aquarium::park::Park park;
    uint8_t parkBufA[aquarium::park::ParkSlotBufBytes]{};
    uint8_t parkBufB[aquarium::park::ParkSlotBufBytes]{};
    Uint32 parkRetryMs = 0;
    Uint32 parkLastWriteMs = 0;
    Uint32 parkLoadRetryMs = 0;
    uint8_t parkLoadRetryFails = 0;
    auto localDateCode = []() -> uint32_t {
        const auto nowDay = std::time(nullptr);
        if (auto date = std::localtime(&nowDay)) {
            return uint32_t(date->tm_year + 1900) * 10000u + uint32_t(date->tm_mon + 1) * 100u +
                   uint32_t(date->tm_mday);
        }
        return 0u;
    };
    aquarium::park::DateRefreshPoller datePoller{};
    uint32_t simDateCode = 0u;
    auto refreshParkDate = [&](bool force) {
        if (datePoller.poll(SDL_GetTicks(), force, localDateCode, simDateCode) || force) {
            park.setDate(simDateCode, aquarium::park::TimeSource::HostSystem);
        }
    };
    auto readParkFileSlot = [](int i, uint8_t *buf, size_t cap, size_t &outLen) -> aquarium::park::SlotReadStatus {
        using RS = aquarium::park::SlotReadStatus;
        outLen = 0u;
        const char *path = i ? "build/park_b.dat" : "build/park_a.dat";
        struct stat st{};
        if (::stat(path, &st) != 0) {
            return errno == ENOENT ? RS::NotFound : RS::ReadError;
        }
        if (!S_ISREG(st.st_mode)) return RS::ReadError;
        if (st.st_size == 0) return RS::Corrupted;
        if (static_cast<size_t>(st.st_size) > cap) {
            outLen = static_cast<size_t>(st.st_size);
            return RS::Oversized;
        }
        auto f = std::fopen(path, "rb");
        if (!f) return RS::ReadError;
        const size_t expected = static_cast<size_t>(st.st_size);
        const size_t n = std::fread(buf, 1, expected, f);
        const int extra = std::fgetc(f);
        const bool hadErr = std::ferror(f) != 0;
        std::fclose(f);
        if (hadErr || n != expected) return RS::ReadError;
        if (extra != EOF) {
            outLen = expected + 1u;
            return RS::Oversized;
        }
        outLen = n;
        return RS::Ok;
    };
    auto savePark = [&](bool force = false) {
        if (!park.dirty || park.isReadOnly()) return;
        const Uint32 nowMs = SDL_GetTicks();
        if (!force && park.hasPermanentSaveError()) return;
        if (!force && park.settingOnlyDirty && park.page == aquarium::park::Controls &&
            Uint32(nowMs - parkLastWriteMs) < 1500u)
            return;
        if (!force && park.saveError && Uint32(nowMs - parkRetryMs) < 4000u) return;
        parkRetryMs = nowMs;
        if (park.saveEncoded(
                [&](int i, const uint8_t *buf, size_t len) {
                    if (smokeTest) return true;
                    auto f = std::fopen(i ? "build/park_b.dat" : "build/park_a.dat", "wb");
                    if (!f) return false;
                    bool ok = std::fwrite(buf, 1, len, f) == len;
                    return std::fclose(f) == 0 && ok;
                },
                parkBufA, sizeof(parkBufA))) {
            parkLastWriteMs = nowMs;
            park.sync(scene);
        } else if (park.playing()) {
            park.pause();
        }
    };
    auto loadPark = [&]() {
        const auto st = park.loadSlots(readParkFileSlot, parkBufA, parkBufB, sizeof(parkBufA));
        if (st == aquarium::park::ParkLoadStatus::Empty) {
            park.data.seed = static_cast<uint32_t>(SDL_GetPerformanceCounter()) | 1u;
        }
        if (!park.isReadOnly()) {
            parkLoadRetryFails = 0u;
            if (park.migrationPending) savePark(false);
            park.sync(scene);
        }
    };
    if (!smokeTest) loadPark();
    refreshParkDate(true);
    aquarium::FishGuide guide;
    aquarium::AquariumDragGesture dragGesture;
    std::vector<uint16_t> pixels(aquarium::W * aquarium::H);
    bool running = true, paused = false, night = false, screenSleeping = false;
    aquarium::PowerStatus simPower{3.94f, 75, true, false, false, false, 0.0f};
    int simClockMin = 17 * 60 + 45;
    int editClockMin = simClockMin;
    uint8_t prevUnlockedHidden = scene.unlockedHidden;
    int8_t pendingDiscoverySpecies = -1;
    scene.applyClockMinutes(simClockMin, true);
    scene.applyCalendarDate({2026, 12, 19});
    scene.setLiveWeather(14, aquarium::WeatherKind::Clear);
    scene.triggerDailyGreeting();
    float shutdownPreview = -1.0f;
    Uint64 last = SDL_GetPerformanceCounter();
    int frames = 0;
    aquarium::sim::SimulatorInput simInput{};
    using Action = aquarium::FishGuide::Action;
    const auto tankTouch = [&](const aquarium::TouchPoint *point) {
        if (dragGesture.sample(scene, point, !guide.overlayOpen(), SDL_GetTicks())) {
            if (dragGesture.consumeClamLongPress()) scene.triggerMusicBubbles();
            if (dragGesture.consumeCaveLongPress()) scene.startHideSeekGame();
            if (dragGesture.consumeCrabLongPress()) scene.cycleCrabHat();
            aquarium::AquariumDragGesture::Target tapWhich{};
            aquarium::TouchPoint propTap{};
            if (dragGesture.consumePropTap(tapWhich, propTap)) {
                using T = aquarium::AquariumDragGesture::Target;
                if (tapWhich == T::Cave) scene.tapCave(propTap.x, propTap.y);
                else if (tapWhich == T::Clam) scene.tapClam(propTap.x, propTap.y);
                else if (tapWhich == T::Anemone) scene.tapAnemone(propTap.x, propTap.y);
                else if (tapWhich == T::Crab) scene.tapCrab(propTap.x, propTap.y);
                else if (tapWhich == T::Charm) scene.tapCharm(propTap.x, propTap.y);
                else if (tapWhich == T::Chest) scene.tapChest(propTap.x, propTap.y);
                else if (tapWhich == T::AirStone) scene.tapAirStone(propTap.x, propTap.y);
                else if (tapWhich == T::Snail) scene.tapSnail(propTap.x, propTap.y);
                else if (tapWhich == T::Grass || tapWhich == T::WaterPlant) {
                    if (!scene.wipeMist(propTap.x, propTap.y) && !scene.interact(propTap.x, propTap.y)) {
                        scene.tapWater(propTap.x, propTap.y);
                    }
                }
            }
            scene.endStir();
            return;
        }
        const bool wasOpen = guide.opened();
        const bool wasSettings = guide.settingsOpened();
        const unsigned curPage = guide.page();
        const bool curPageUnlocked = (curPage >= aquarium::TotalSpeciesCount) || scene.isUnlocked(curPage);
        const bool curCanHat = (curPage < aquarium::TotalSpeciesCount) && curPageUnlocked && (scene.affectionStars(curPage) >= 3);
        const Action action = guide.sample(point, SDL_GetTicks(), !scene.hudVisible(), scene.clockPillVisible(),
                                           scene.pureView() == aquarium::PureViewMode::BigClock,
                                           scene.ambientMode() == aquarium::AmbientMode::Jukebox,
                                           scene.bigClockStyle() == aquarium::BigClockStyle::AnalogDial,
                                           scene.isNightlightMode(), curPageUnlocked, curCanHat);
        if (action == Action::OpenPark) {
            simInput.enterPark(park, scene, guide, dragGesture, [&]() { refreshParkDate(true); });
            return;
        }
        if (!wasSettings && guide.settingsOpened()) {
            editClockMin = scene.currentClockMinutes() >= 0 ? scene.currentClockMinutes() : simClockMin;
        }
        if (!wasOpen && guide.opened()) {
            if (scene.hasUnreadDiscovery() && pendingDiscoverySpecies >= 0 &&
                pendingDiscoverySpecies < aquarium::TotalSpeciesCount) {
                guide.setPage(static_cast<unsigned>(pendingDiscoverySpecies));
                pendingDiscoverySpecies = -1;
            }
            scene.clearUnreadDiscovery();
        }
        if (point && scene.pureView() != aquarium::PureViewMode::Off &&
            (guide.activePopup() == aquarium::FishGuide::Popup::Brightness ||
             guide.activePopup() == aquarium::FishGuide::Popup::Volume ||
             (point->y < 42 && scene.hudVisible()))) {
            scene.peekHud(6.0f);
        }
        if (guide.stirringWater()) {
            const auto pos = guide.touchPosition();
            scene.stirWater(pos.x, pos.y);
        } else {
            scene.endStir();
        }
        const auto position = (action == Action::Pinch || action == Action::PinchTick)
                            ? guide.touchPosition() : guide.feedingPoint();
        if (scene.isNightlightMode() && action == Action::Single)
            scene.interact(position.x, position.y);
        else if (action == Action::Pinch && scene.clamAtTouch(position.x, position.y))
            scene.triggerMusicBubbles();
        else if (action == Action::Single && !scene.wipeMist(position.x, position.y) && !scene.interact(position.x, position.y))
            scene.tapWater(position.x, position.y);
        else if (action == Action::Pinch || action == Action::PinchTick)
            scene.scatterFood(position.x, position.y, action == Action::Pinch ? 3u : 2u);
        else if (action == Action::InstantSnap) {
            scene.triggerInstantSnap();
            scene.consumeInstantSnap(); // Preview only. The simulator has no device album.
        }
        else if (action == Action::BrightnessSlide) scene.setBrightnessNormalized(guide.sliderNormalized());
        else if (action == Action::VolumeSlide) {
            const uint8_t pct = static_cast<uint8_t>(guide.sliderNormalized() * 100.0f + 0.5f);
            scene.setVolume(pct <= 2 ? 0 : pct);
        } else if (action == Action::ToggleQuiet) scene.toggleManualDayNight();
        else if (action == Action::ToggleMute) scene.toggleMute();
        else if (action == Action::ToggleAmbient) scene.cycleAmbientMode();
        else if (action == Action::NextJukeTrack) {
            static uint8_t simJuke = 0;
            simJuke = uint8_t((simJuke + 1u) % 3u);
            scene.showJukeboxTrackBanner(simJuke, false);
        } else if (action == Action::CyclePureView) scene.cyclePureView();
        else if (action == Action::CycleClockStyle) scene.cycleBigClockStyle(+1);
        else if (action == Action::CycleClockStylePrev) scene.cycleBigClockStyle(-1);
        else if (action == Action::TogglePureViewQuick) scene.togglePureViewQuick();
        else if (action == Action::StartLaserToy) {
            if (scene.laserActive()) scene.stopLaserToy();
            else scene.startLaserToy();
        } else if (action == Action::StartBreathing) {
            if (scene.breathingActive()) scene.stopBreathingGuide();
            else scene.startBreathingGuide();
        } else if (action == Action::GuidePin) scene.togglePinned(guide.page());
        else if (action == Action::GuideCycleHat) {
            if (guide.page() < aquarium::TotalSpeciesCount && scene.affectionStars(guide.page()) >= 3) {
                scene.cycleSpeciesHat(guide.page());
                guide.triggerPreviewReact();
            }
        }
        else if (action == Action::ToggleGlassMist) scene.setGlassMistEnabled(!scene.isGlassMistEnabled());
        else if (action == Action::CycleHydrate) scene.cycleHydrateMinutes();
        else if (action == Action::PeekHud) scene.peekHud(6.0f);
        else if (action == Action::CycleBrightness) scene.cycleBrightnessStep();
        else if (action == Action::ToggleAutoDay) scene.setAutoDayNight(!scene.isAutoDayNight());
        else if (action == Action::ToggleAutoDim) scene.setAutoDim(!scene.isAutoDimEnabled());
        else if (action == Action::ToggleHourlyChime) scene.setHourlyChimeEnabled(!scene.isHourlyChimeEnabled());
        else if (action == Action::CycleAlarm) scene.cycleAlarmPreset();
        else if (action == Action::ToggleBubbleClock) scene.setShowBubbleClock(!scene.isBubbleClockShown());
        else if (action == Action::CycleAutoSleep) scene.cycleAutoSleep();
        else if (action == Action::CycleTheme) scene.cycleTheme();
        else if (action == Action::CycleEcoPreset) scene.cycleEcoPreset();
        else if (action == Action::RandomizeTank) { scene.randomizeTank(); guide.close(); }
        else if (action == Action::ResetDefaultLayout) { scene.resetDefaultLayout(); guide.close(); }
        else if (action == Action::ClearCacheConfirmed) {
            scene = aquarium::Scene(static_cast<uint32_t>(SDL_GetPerformanceCounter()));
            scene.applyClockMinutes(simClockMin, true);
            scene.applyCalendarDate({2026, 12, 19});
            park.sync(scene);
            scene.showCacheClearedBanner();
            guide.close();
        } else if (action == Action::GuideNextInTank) {
            guide.setPage(scene.nextInTankSpecies(guide.page()));
        }
        else if (action == Action::SyncNetwork) {
            scene.setLiveWeather(22, aquarium::WeatherKind::Clear);
            scene.showSyncBanner(aquarium::SyncBanner::SyncOk);
        } else if (action == Action::SleepScreen) {
            screenSleeping = true;
            guide.cancel();
            dragGesture.cancel(scene);
        } else if (action == Action::TouchShutdown) {
            shutdownPreview = 0.0f;
        }
        else if (action == Action::StartWifiPortal) scene.showSyncBanner(aquarium::SyncBanner::NeedWifi);
        else if (action == Action::StartPomo15 || action == Action::StartPomo25 || action == Action::StartPomo45) {
            if (scene.shortTimerMode()) {
                const uint8_t mins = action == Action::StartPomo15 ? 3 : action == Action::StartPomo45 ? 10 : 5;
                scene.startShortTimer(mins);
            } else {
                const uint8_t mins = action == Action::StartPomo15 ? 15 : action == Action::StartPomo45 ? 45 : 25;
                scene.startPomodoro(mins);
            }
        } else if (action == Action::StopPomo) {
            if (scene.pomodoroActive() || scene.pomodoroInBreak()) scene.stopPomodoro();
            else {
                scene.toggleShortTimerMode();
                guide.openPopup(aquarium::FishGuide::Popup::Pomodoro);
            }
        }
        else if (action == Action::ReplayWonder) {
            if (guide.selectedWonderSlot() >= 0 && scene.replayWonder(uint8_t(guide.selectedWonderSlot()))) {
                guide.clearSelectedWonder();
                guide.close();
            }
        }
        else if (action == Action::ClockHourDec) editClockMin = ((editClockMin / 60 + 23) % 24) * 60 + (editClockMin % 60);
        else if (action == Action::ClockHourInc) editClockMin = ((editClockMin / 60 + 1) % 24) * 60 + (editClockMin % 60);
        else if (action == Action::ClockMinDec) editClockMin = (editClockMin / 60) * 60 + ((editClockMin % 60 + 59) % 60);
        else if (action == Action::ClockMinInc) editClockMin = (editClockMin / 60) * 60 + ((editClockMin % 60 + 1) % 60);
        else if (action == Action::SaveClockTime) { simClockMin = editClockMin; scene.applyClockMinutes(simClockMin, false); }
        else if (action == Action::SelectCharm) {
            const uint8_t slot = guide.chosenCharmSlot();
            if (slot == 0) scene.equipCharm(0);
            else scene.toggleCharm(uint8_t(slot - 1u));
        }
        else if (action == Action::ToggleSceneryProp) scene.toggleProp(guide.chosenSceneryProp());
        else if (action == Action::RandomizeScenery) scene.randomizeSceneryOnly(true);
        else if (action == Action::ToggleDailyScenery) scene.toggleDailySceneryRotate();
        else if (action == Action::ToggleAllScenery) scene.toggleAllOrMinimalScenery();
        else if (action == Action::GuideInvite) {
            if (scene.toggleSpeciesInTank(guide.page())) guide.triggerPreviewReact();
        } else if (action == Action::GuidePoke && scene.isUnlocked(guide.page()) && !guide.previewResetting()) {
            scene.addAffection(guide.page(), 1);
        }
    };
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) running = false;
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                simInput.onFocusLost(park, scene, guide, dragGesture);
            } else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                const bool leftDown = (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
                simInput.onFocusGained(leftDown, park, scene, guide, dragGesture);
            }
            if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                if (screenSleeping) {
                    screenSleeping = false;
                    scene.prepareNaturalWake(180.0f);
                    simInput.physicalMouseDown = true;
                    simInput.suppressTankUntilRelease = true;
                    continue;
                }
                simInput.onMouseDown(event.button.x, event.button.y, park, scene, guide, dragGesture,
                                     shutdownPreview >= 0.0f, savePark, tankTouch);
            } else if (event.type == SDL_MOUSEMOTION && simInput.physicalMouseDown) {
                simInput.onMouseMoveOrHold(event.motion.x, event.motion.y, park, scene, guide, dragGesture,
                                           shutdownPreview >= 0.0f, savePark, tankTouch);
            } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) {
                simInput.onMouseUp(park, scene, guide, dragGesture, shutdownPreview >= 0.0f, savePark, tankTouch);
            }
            if (event.type != SDL_KEYDOWN || event.key.repeat) continue;
            if (screenSleeping) {
                screenSleeping = false;
                scene.prepareNaturalWake(180.0f);
                continue;
            }
            if (park.active() &&
                aquarium::park::parkIsForegroundVisible(park.active(), scene.sunriseWakeNeeded(),
                                                        scene.isAlarmRinging())) {
                if (event.key.keysym.sym == SDLK_ESCAPE) {
                    simInput.onEscapeInPark(park, scene, savePark);
                }
                continue;
            }
            switch (event.key.keysym.sym) {
                case SDLK_a:
                    simInput.enterPark(park, scene, guide, dragGesture, [&]() { refreshParkDate(true); });
                    break;
                case SDLK_ESCAPE:
                    if (guide.overlayOpen()) guide.close(); else running = false;
                    break;
                case SDLK_LEFT: if (guide.opened()) guide.next(-1); break;
                case SDLK_RIGHT: if (guide.opened()) guide.next(1); break;
                case SDLK_SPACE: paused = !paused; break;
                case SDLK_m: scene.shake(); break;
                case SDLK_k: if (!guide.overlayOpen()) scene.setQuiet(!scene.isQuiet()); break;
                case SDLK_t: scene.cycleTheme(); break;
                case SDLK_g: scene.spawnGlassMist(); break;
                case SDLK_b: scene.triggerMusicBubbles(); break;
                case SDLK_v: scene.cyclePureView(); break;
                case SDLK_s: if (!guide.overlayOpen()) scene.setMuted(!scene.isMuted()); break;
                case SDLK_p:
                    if (simPower.usbPowered) { simPower = {3.52f, 12, true, false, true, false, 0.0f}; }
                    else if (simPower.lowBattery) { simPower = {3.94f, 75, true, false, false, false, 0.0f}; }
                    else { simPower = {4.18f, 98, true, true, false, false, 0.0f}; }
                    break;
                case SDLK_o: shutdownPreview = 0.0f; break;
                case SDLK_n:
                    night = !night;
                    scene.setDaylight(night ? 0 : 1);
                    break;
                case SDLK_1: scene.spawnWonder(aquarium::WonderType::Whale); break;
                case SDLK_2: scene.spawnWonder(aquarium::WonderType::Manta); break;
                case SDLK_3: scene.spawnWonder(aquarium::WonderType::Submarine); break;
                case SDLK_4: scene.spawnWonder(aquarium::WonderType::Mermaid); break;
                case SDLK_5: scene.spawnWonder(aquarium::WonderType::MoonJellies); break;
                case SDLK_6: scene.spawnWonder(aquarium::WonderType::Bottle); break;
                case SDLK_7: scene.spawnWonder(aquarium::WonderType::RainRainbow); break;
                case SDLK_8: scene.spawnWonder(aquarium::WonderType::BlueTears); break;
                case SDLK_9: scene.spawnLanternfish(); break;
                case SDLK_0: scene.spawnBubbleCat(); break;
                case SDLK_l: scene.bloomLotusNow(); break;
                case SDLK_h: scene.gentleGlassKnock(); break;
                case SDLK_c: scene.cycleBigClockStyle(); break;
                case SDLK_d:
                    if (!scene.isNightlightMode()) scene.setPureView(aquarium::PureViewMode::Nightlight);
                    else scene.cycleNightlightColorTone();
                    break;
            }
        }

        if (simInput.physicalMouseDown) {
            simInput.onMouseMoveOrHold(simInput.mouse.x, simInput.mouse.y, park, scene, guide, dragGesture,
                                       shutdownPreview >= 0.0f, savePark, tankTouch);
        }
        const Uint8 *keys = SDL_GetKeyboardState(nullptr);
        if (guide.opened()) { scene.clearUnreadDiscovery(); scene.setTilt(0, 0); }
        else scene.setTilt(.5f * (keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]),
                      .5f * (keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP]));
        const Uint64 now = SDL_GetPerformanceCounter();
        const float elapsed = float(now - last) / SDL_GetPerformanceFrequency();
        last = now;
        const float dt = std::min(elapsed, .1f);
        if (!smokeTest && park.loadRetryNeeded && !park.dirty) {
            const Uint32 nowMs = SDL_GetTicks();
            const uint8_t shift = parkLoadRetryFails > 0u ? uint8_t(std::min<uint8_t>(parkLoadRetryFails - 1u, 4u)) : 0u;
            const Uint32 backoffMs = std::min<Uint32>(60000u, 4000u << shift);
            if (parkLoadRetryFails == 0u || Uint32(nowMs - parkLoadRetryMs) >= backoffMs) {
                parkLoadRetryMs = nowMs;
                loadPark();
                if (park.loadStatus == aquarium::park::ParkLoadStatus::ReadError && parkLoadRetryFails < 255u) {
                    ++parkLoadRetryFails;
                }
            }
        }
        refreshParkDate(false);
        guide.step(dt);
        if (!guide.overlayOpen() && (guide.pinchChargeProgress() > 0.08f || guide.pinchSprinkling())) {
            const auto tp = guide.touchPosition();
            scene.anticipateFeed(tp.x, tp.y);
        }
        const bool parkObscured =
            aquarium::park::syncParkWithForeground(park, scene, simInput.parkObscuredByAlarm);
        const bool parkFgVisible = park.active() && !parkObscured;
        if (!paused && !screenSleeping) {
            if (parkFgVisible) scene.stepBackgroundOnly(dt);
            else scene.step(dt);
        }
        if (parkFgVisible) {
            park.imu = true;
            park.tilt.fx = keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT];
            park.tilt.fy = keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP];
            park.tick(dt);
        } else if (!park.active() && park.consumeTankTreat()) {
            scene.dropFairyTreat(108.0f, 44.0f);
            scene.dropFairyTreat(160.0f, 38.0f);
            scene.dropFairyTreat(212.0f, 46.0f);
        }
        savePark();
        if (scene.unlockedHidden != prevUnlockedHidden) {
            const uint8_t newly = static_cast<uint8_t>(scene.unlockedHidden & ~prevUnlockedHidden);
            for (unsigned hs = 0; hs < aquarium::HiddenSpeciesCount; ++hs) {
                if (newly & (1u << hs)) {
                    pendingDiscoverySpecies = static_cast<int8_t>(aquarium::speciesForHiddenSlot(hs));
                    break;
                }
            }
            prevUnlockedHidden = scene.unlockedHidden;
        }
        if (screenSleeping) {
            std::fill(pixels.begin(), pixels.end(), uint16_t(0));
        } else if (shutdownPreview >= 0.0f) {
            shutdownPreview += dt * 0.62f;
            aquarium::drawShutdownAnimation(pixels.data(), shutdownPreview, scene.time, &scene);
            if (shutdownPreview >= 1.15f) shutdownPreview = -1.0f;
        } else if (aquarium::park::parkIsForegroundVisible(park.active(), scene.sunriseWakeNeeded(),
                                                           scene.isAlarmRinging())) {
            park.draw(pixels.data(), scene);
        } else if (guide.diagnosticsOpened()) {
            aquarium::HardwareDiagView dv{};
            dv.fps = 60.0f; dv.cpuMhz = 240; dv.touchOk = true;
            dv.usbPowered = simPower.usbPowered; dv.vbat = simPower.voltage; dv.batPct = simPower.percent;
            dv.ecoMode = simPower.ecoMode;
            const char *simSsid = scene.networkSsid();
            if (simSsid && simSsid[0]) {
                std::snprintf(dv.wifiSsid, sizeof(dv.wifiSsid), "%s", simSsid);
            }
            aquarium::drawDiagnosticsCard(pixels.data(), dv, scene.time);
        } else if (guide.opened()) {
            aquarium::drawFishGuide(pixels.data(), guide.page(), scene.time, guide.position(), &scene, guide.previewReaction(), guide.selectedWonderSlot(), 0, guide.guideGridOpened(), guide.sceneryTab(), guide.previewYaw(), guide.previewPitch(), guide.previewSpinning());
        } else if (guide.settingsOpened()) {
            aquarium::drawSettingsMenu(pixels.data(), scene, simPower, guide.settingsTab(), editClockMin,
                                       guide.clearCacheStage(), guide.clearCacheTimeFrac(), guide.touchShutdownHold());
        } else {
            const auto tp = guide.touchPosition();
            aquarium::drawAquarium(pixels.data(), scene, &simPower, guide.activePopup(), guide.pressedButton(),
                                   guide.pinchChargeProgress(), tp.x, tp.y, guide.pinchSprinkling(), guide.popupEase());
        }

        SDL_UpdateTexture(texture, nullptr, pixels.data(), aquarium::W * sizeof(uint16_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
        if (smokeTest && ++frames == 3) running = false;
        SDL_Delay(16);
    }
    park.pause();savePark(true);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
