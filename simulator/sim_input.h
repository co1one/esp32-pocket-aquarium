#pragma once
#include "../src/fish_guide.h"
#include "../src/grass_drag.h"
#include "../src/park.h"
#include <SDL.h>

namespace aquarium {
namespace sim {

// Shared desktop simulator input state machine (used by simulator/main.cpp and Round 4 tests).
// Strictly separates physical mouse button state from logical cross-page suppression so exiting
// Park or dismissing an alarm never drops the real SDL_MOUSEBUTTONUP event and never leaks
// a held press onto the Aquarium or re-entered Park.
struct SimulatorInput {
    bool physicalMouseDown = false;
    bool suppressTankUntilRelease = false;
    bool parkObscuredByAlarm = false;
    TouchPoint mouse{};

    template <class SaveParkFn, class TankTouchFn>
    void onMouseDown(int x, int y, park::Park &park, Scene &scene, FishGuide &guide,
                     AquariumDragGesture &drag, bool shutdownOverlay, SaveParkFn &&savePark,
                     TankTouchFn &&tankTouch) {
        physicalMouseDown = true;
        suppressTankUntilRelease = false;
        mouse = {x, y};
        const auto fgOwner =
            park::resolveParkForeground(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
        if (fgOwner != park::ForegroundOwner::Aquarium) {
            bool dismissedAlarm = false;
            if (park::dispatchParkForegroundTouch(park, scene, true, true, x, y, shutdownOverlay,
                                                  dismissedAlarm)) {
                if (dismissedAlarm) {
                    guide.cancel();
                    drag.cancel(scene);
                    suppressTankUntilRelease = true;
                } else if (fgOwner == park::ForegroundOwner::Park) {
                    savePark();
                    if (!park.active()) {
                        parkObscuredByAlarm = false;
                        // Keep physicalMouseDown=true so the real SDL_MOUSEBUTTONUP still releases Park cleanly!
                        suppressTankUntilRelease = true;
                    }
                }
                return;
            }
        }
        tankTouch(&mouse);
    }

    template <class SaveParkFn, class TankTouchFn>
    void onMouseMoveOrHold(int x, int y, park::Park &park, Scene &scene, FishGuide &guide,
                           AquariumDragGesture &drag, bool shutdownOverlay, SaveParkFn &&savePark,
                           TankTouchFn &&tankTouch) {
        if (!physicalMouseDown) return;
        mouse = {x, y};
        if (suppressTankUntilRelease) {
            if (park.active()) park.armReleaseGuard();
            return;
        }
        const auto fgOwner =
            park::resolveParkForeground(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
        if (fgOwner != park::ForegroundOwner::Aquarium) {
            bool dismissedAlarm = false;
            if (park::dispatchParkForegroundTouch(park, scene, true, false, x, y, shutdownOverlay,
                                                  dismissedAlarm)) {
                if (dismissedAlarm) {
                    guide.cancel();
                    drag.cancel(scene);
                    suppressTankUntilRelease = true;
                } else if (fgOwner == park::ForegroundOwner::Park) {
                    savePark();
                    if (!park.active()) {
                        parkObscuredByAlarm = false;
                        suppressTankUntilRelease = true;
                    }
                }
                return;
            }
        }
        tankTouch(&mouse);
    }

    template <class SaveParkFn, class TankTouchFn>
    void onMouseUp(park::Park &park, Scene &scene, FishGuide &guide, AquariumDragGesture &drag,
                   bool shutdownOverlay, SaveParkFn &&savePark, TankTouchFn &&tankTouch) {
        (void)guide;
        (void)drag;
        const bool wasDown = physicalMouseDown;
        physicalMouseDown = false;
        if (suppressTankUntilRelease) {
            suppressTankUntilRelease = false;
            // Deliver real physical release to Park even if Park already transitioned to Closed!
            if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
            return;
        }
        if (!wasDown) {
            if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
            return;
        }
        const auto fgOwner =
            park::resolveParkForeground(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
        if (fgOwner != park::ForegroundOwner::Aquarium) {
            bool dismissedAlarm = false;
            park::dispatchParkForegroundTouch(park, scene, false, false, 0, 0, shutdownOverlay,
                                              dismissedAlarm);
            if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
            if (fgOwner == park::ForegroundOwner::Park) savePark();
            return;
        }
        if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
        for (int i = 0; i < 3; ++i) {
            tankTouch(nullptr);
            if (park.active()) break;
        }
    }

    void onFocusLost(park::Park &park, Scene &scene, FishGuide &guide, AquariumDragGesture &drag) {
        physicalMouseDown = false;
        suppressTankUntilRelease = false;
        park.pause();
        if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
        guide.cancel();
        drag.cancel(scene);
    }

    void onFocusGained(bool leftButtonDownNow, park::Park &park, Scene &scene, FishGuide &guide,
                       AquariumDragGesture &drag) {
        if (!leftButtonDownNow) {
            physicalMouseDown = false;
            suppressTankUntilRelease = false;
            if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
            guide.cancel();
            drag.cancel(scene);
        }
    }

    template <class RefreshDateFn>
    void enterPark(park::Park &park, Scene &scene, FishGuide &guide, AquariumDragGesture &drag,
                   RefreshDateFn &&refreshDate) {
        guide.close();
        guide.cancel();
        drag.cancel(scene);
        refreshDate();
        parkObscuredByAlarm = false;
        if (!physicalMouseDown && park.needsTouchRelease()) {
            park.touch(false, 0, 0, scene);
        }
        park.enter();
        if (physicalMouseDown) {
            park.armReleaseGuard();
            suppressTankUntilRelease = true;
        }
    }

    template <class SaveParkFn>
    void onEscapeInPark(park::Park &park, Scene &scene, SaveParkFn &&savePark) {
        if (park.playing()) {
            park.pause();
            savePark();
            return;
        }
        const bool heldNow = physicalMouseDown;
        park.touch(false, 0, 0, scene);
        park.touch(true, 10, 10, scene);
        if (!heldNow) {
            park.touch(false, 0, 0, scene);
        } else {
            park.armReleaseGuard();
            if (!park.active()) suppressTankUntilRelease = true;
        }
        savePark();
    }
};

} // namespace sim
} // namespace aquarium
