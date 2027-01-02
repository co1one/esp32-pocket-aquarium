#pragma once
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include "touch_input.h"
#include "power_logic.h"
#include "polaroid_store.h"
#include "time_utils.h"

namespace aquarium {
class FishGuide {
public:
    enum class Popup : uint8_t { None = 0, Brightness = 1, Volume = 2, Pomodoro = 3 };
    enum class PressedBtn : uint8_t { None = 0, Bright, Battery, Clock, Sound, Quiet, Guide };
    enum class Action {
        None, Single, Pinch, PinchTick,
        ToggleQuiet, ToggleMute, ToggleAmbient, CycleBrightness,
        ToggleAutoDay, ToggleAutoDim, CycleAlarm, ToggleBubbleClock, ToggleHourlyChime, CycleAutoSleep, CycleTheme, CycleEcoPreset,
        RandomizeTank, ResetDefaultLayout, ClearCacheConfirmed,
        CyclePureView, CycleClockStyle, CycleClockStylePrev, TogglePureViewQuick, ToggleGlassMist, CycleHydrate, PeekHud, SyncNetwork, StartWifiPortal,
        ClockHourDec, ClockHourInc, ClockMinDec, ClockMinInc, SaveClockTime,
        StartPomo15, StartPomo25, StartPomo45, StopPomo,
        StartLaserToy, StartBreathing, StartPhoneStudio,
        BrightnessSlide, BrightnessSlideEnd,
        VolumeSlide, VolumeSlideEnd,
        GuidePoke, GuideInvite, GuidePin, GuideCycleHat, GuideNextInTank, SelectCharm, ReplayWonder,
        OpenAlbum, AlbumPrev, AlbumNext, AlbumDelete, AlbumClose,
        InstantSnap, OpenPark, AlbumToggleSlideshow, OpenDiagnostics, NextJukeTrack,
        SleepScreen, TouchShutdown,
        ToggleSceneryProp, RandomizeScenery, ToggleDailyScenery, ToggleAllScenery,
        CycleWeatherMode,
        CycleWakePolicy,
        StorageRepairRetry, StorageRepairFormat
    };

    bool opened() const { return open; }
    bool guideGridOpened() const { return open && guideGrid; }
    void closeGuideGrid() { guideGrid = false; }
    bool albumOpened() const { return albumOpen; }
    void setAlbumOpened(bool v) { albumOpen = v; albumConfirmDel = false; albumDelTimer = 0.0f; if (!v) albumSlide = false; }
    bool albumSlideshow() const { return albumOpen && albumSlide; }
    void setAlbumSlideshow(bool v) { albumSlide = albumOpen && v; }
    bool albumDeleteArmed() const { return albumConfirmDel; }
    void resetAlbumDelete() { albumConfirmDel = false; albumDelTimer = 0.0f; }
    void setAlbumCountHint(uint8_t n) { albumCountHint = n; if (n == 0u) resetAlbumDelete(); if (n <= 1u) albumSlide = false; }
    bool settingsOpened() const { return settingsOpen; }
    bool diagnosticsOpened() const { return diagOpen; }
    void closeDiagnostics() { diagOpen = false; }
    uint8_t settingsTab() const { return tab; }
    void setSettingsTab(uint8_t nextTab) { tab = nextTab <= 2 ? nextTab : 0; resetClearCacheConfirm(); resetStorageRepairConfirm(); resetTouchShutdown(); }
    float touchShutdownHold() const { return shutdownBtnPress ? shutdownHoldFrac : 0.0f; }
    void resetTouchShutdown() { shutdownBtnPress = false; shutdownSent = false; shutdownHoldFrac = 0.0f; }
    uint8_t clearCacheStage() const { return clearConfirmStage; }
    float clearCacheTimeFrac() const { return clearConfirmStage > 0 ? std::max(0.0f, std::min(1.0f, clearConfirmTimer / 4.0f)) : 0.0f; }
    void resetClearCacheConfirm() { clearConfirmStage = 0; clearConfirmTimer = 0.0f; }
    void setStorageFault(bool fault) {
        storageFault = fault;
        if (!fault) resetStorageRepairConfirm();
    }
    bool storageNeedsRepair() const { return storageFault; }
    void armStorageRepairConfirm() {
        if (!storageFault) return;
        storageRepairArmed = true;
        storageRepairTimer = 6.0f;
    }
    void resetStorageRepairConfirm() { storageRepairArmed = false; storageRepairTimer = 0.0f; }
    uint8_t storageRepairStage() const { return (storageFault && storageRepairArmed) ? 1u : 0u; }
    float storageRepairTimeFrac() const {
        return (storageFault && storageRepairArmed) ? std::max(0.0f, std::min(1.0f, storageRepairTimer / 6.0f)) : 0.0f;
    }
    static constexpr int CameraX = 79, CameraY = 21;
    Popup activePopup() const { return popup; }
    PressedBtn pressedButton() const {
        if (!held || open || settingsOpen) return PressedBtn::None;
        if (brightPress) return PressedBtn::Bright;
        if (settingsPress) return PressedBtn::Battery;
        if (clockPress) return PressedBtn::Clock;
        if (soundPress) return PressedBtn::Sound;
        if (quietPress) return PressedBtn::Quiet;
        if (bookBtnPress) return PressedBtn::Guide;
        return PressedBtn::None;
    }
    bool isHeld() const { return held; }
    bool isBookHolding() const { return held && bookBtnPress; }
    bool overlayOpen() const { return open || settingsOpen || albumOpen || diagOpen || popup != Popup::None; }
    unsigned page() const { return selected; }
    float position() const { return visual; }
    float sliderNormalized() const { return sliderVal; }
    uint8_t chosenCharmSlot() const { return charmSlot; }
    uint8_t sceneryTab() const { return scnTab; }
    void setSceneryTab(uint8_t nextTab) { scnTab = nextTab <= 2 ? nextTab : 0; }
    uint8_t chosenSceneryProp() const { return scnPropIdx; }
    int8_t selectedWonderSlot() const { return wonderSlot; }
    void clearSelectedWonder() { wonderSlot = -1; }
    void close() { open = false; guideGrid = false; bookBtnPress = false; settingsOpen = false; albumOpen = false; albumSlide = false; albumConfirmDel = false; albumDelTimer = 0.0f; diagOpen = false; resetClearCacheConfirm(); resetStorageRepairConfirm(); resetTouchShutdown(); resetPreviewSpin(); popup = Popup::None; popupTimer = 0; visual = selected; }
    void closePopup() { popup = Popup::None; popupTimer = 0; }
    void openPopup(Popup p) {
        if (open || settingsOpen) return;
        if (p != Popup::None && p != popup) popupAnim = 0.0f;
        popup = p;
        popupTimer = p == Popup::None ? 0.0f : PopupDuration;
    }
    float popupEase() const {
        const float t = popupAnim < 0.0f ? 0.0f : (popupAnim > 1.0f ? 1.0f : popupAnim);
        const float inv = 1.0f - t;
        return 1.0f - inv * inv * inv;
    }
    void setPage(unsigned page) {
        selected = page % GuidePageCount;
        if (selected < TotalSpeciesCount) lastFishPage = selected;
        visual = static_cast<float>(selected);
        previewReact = 0.0f;
        resetPreviewSpin();
    }
    bool wristFlipGuide(int delta) {
        if (!open || guideGrid || delta == 0) return false;
        next(delta > 0 ? 1 : -1);
        return true;
    }
    void cancel() {
        held = dragging = waterPress = waterStir = false;
        brightPress = brightSliderPress = volSliderPress = volMutePress = volAmbientPress = volNextPress = false;
        soundPress = quietPress = settingsPress = clockPress = bigClockSwipeArmed = pomoBtnPress = hudPeekPress = dismissPress = false;
        soundLongSent = pinchSent = false;
        previewSpinPress = previewSpinActive = false;
        resetTouchShutdown();
    }
    void step(float dt) {
        if (dt > 0) {
            previewReact = std::max(0.0f, previewReact - dt);
            // v36.0 Free 360-deg 3D turntable with silky water-drag inertia + double-tap smooth re-center!
            if (!previewSpinActive) {
                const float dtCl = std::min(dt, 0.05f);
                if (previewResetActive) {
                    const float ease = 1.0f - std::exp(-8.5f * dtCl);
                    previewYawRad = wrapYawPi(previewYawRad + (-previewYawRad) * ease);
                    previewPitchRad += (0.0f - previewPitchRad) * ease;
                    previewYawVel = 0.0f;
                    if (std::fabs(previewYawRad) < 0.006f && std::fabs(previewPitchRad) < 0.006f) {
                        previewYawRad = 0.0f;
                        previewPitchRad = 0.0f;
                        previewResetActive = false;
                    }
                } else if (std::fabs(previewYawVel) > 0.001f) {
                    previewYawRad = wrapYawPi(previewYawRad + previewYawVel * dtCl);
                    previewYawVel *= std::exp(-3.5f * dtCl);
                    const int8_t sec = yawQuadrant(previewYawRad);
                    if (sec != lastTickSector) {
                        lastTickSector = sec;
                        turntableTickPending = true;
                    }
                    if (std::fabs(previewYawVel) < 0.015f) previewYawVel = 0.0f;
                }
                previewPitchRad = std::max(-0.52f, std::min(0.52f, previewPitchRad));
            }
        }
        if (clearConfirmStage > 0 && dt > 0) {
            clearConfirmTimer -= dt;
            if (clearConfirmTimer <= 0.0f) resetClearCacheConfirm();
        }
        if (storageRepairArmed && dt > 0) {
            storageRepairTimer -= dt;
            if (storageRepairTimer <= 0.0f) resetStorageRepairConfirm();
        }
        if (albumConfirmDel && dt > 0) {
            albumDelTimer -= dt;
            if (albumDelTimer <= 0.0f) resetAlbumDelete();
        }
        if (popup != Popup::None && dt > 0) {
            if (popupAnim < 1.0f) popupAnim = std::min(1.0f, popupAnim + dt / 0.115f);
            if (!held) {
                popupTimer -= dt;
                if (popupTimer <= 0.0f) {
                    popup = Popup::None;
                    popupTimer = 0.0f;
                }
            }
        }
        if (!open || dragging || dt <= 0) return;
        float target = static_cast<float>(selected);
        const float difference = target - visual;
        if (difference > GuidePageCount * .5f) target -= GuidePageCount;
        else if (difference < -GuidePageCount * .5f) target += GuidePageCount;
        visual += (target - visual) * std::min(1.0f, dt * 13);
        if (std::fabs(target - visual) < .003f) visual = target;
    }
    void next(int direction) {
        const int count = GuidePageCount;
        const int candidate = (static_cast<int>(selected) + direction % count + count) % count;
        selected = static_cast<unsigned>(candidate);
        if (selected < TotalSpeciesCount) lastFishPage = selected;
        previewReact = 0.0f;
        resetPreviewSpin();
    }

    TouchPoint feedingPoint() const { return start; }
    // Intentional gliding (>=22px from press point) activates water stirring & firefly wand,
    // NEVER stealing stationary long-press food scattering (which tolerates up to 18px finger wobble!).
    bool stirringWater() const { return held && waterPress && waterStir && !pinchSent; }
    // Subtle contracting golden gathering ring shown while holding still 110ms..340ms for pinch-sprinkle!
    float pinchChargeProgress() const {
        if (!held || !waterPress || waterStir || pinchSent) return 0.0f;
        const uint32_t elapsed = diffMs(lastSampleMs, startedMs);
        if (elapsed < 110u || elapsed > 5000u) return 0.0f;
        const float t = float(elapsed - 110u) / float(340u - 110u);
        return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    }
    bool pinchSprinkling() const { return held && waterPress && pinchSent; }
    TouchPoint touchPosition() const { return end; }
    float previewReaction() const { return previewReact; }
    float previewYaw() const { return previewYawRad; }
    float previewPitch() const { return previewPitchRad; }
    bool previewSpinning() const { return previewSpinActive; }
    bool previewResetting() const { return previewResetActive; }
    bool consumeTurntableTick() { const bool v = turntableTickPending; turntableTickPending = false; return v; }
    void triggerPreviewReact() { previewReact = previewReactDurationFor(selected); }

    // Valid null reports debounce release. Callers skip failed I2C reads.
    Action sample(const TouchPoint *point, uint32_t nowMs, bool hudHidden = false,
                  bool clockVisible = true, bool bigClockActive = false, bool jukeboxMode = false,
                  bool analogDialActive = false, bool nightlightActive = false,
                  bool pageUnlocked = true, bool canCycleHat = true,
                  bool clockUncalibrated = false) {
        lastSampleMs = nowMs;
        jukeActive = jukeboxMode;
        curPageUnlocked = pageUnlocked;
        curCanCycleHat = canCycleHat;
        curClockUncalibrated = clockUncalibrated;
        if (!point) {
            if (!held || ++emptySamples != 3) return Action::None;
            held = false;
            dragging = false;
            if (startedInDiag) {
                if (!moved) diagOpen = false;
                return Action::None;
            }
            if (startedInAlbum) return finishAlbum();
            if (startedInGuide) return finishGuide();
            if (startedInSettings) {
                const bool wasHoldShutdown = shutdownBtnPress || shutdownSent;
                resetTouchShutdown();
                if (wasHoldShutdown) return Action::None;
                return finishSettings();
            }
            if (brightSliderPress) {
                brightSliderPress = false;
                popupTimer = PopupDuration;
                return Action::BrightnessSlideEnd;
            }
            if (volSliderPress) {
                volSliderPress = false;
                popupTimer = PopupDuration;
                return Action::VolumeSlideEnd;
            }
            if (volMutePress) {
                volMutePress = false;
                popupTimer = PopupDuration;
                return !moved ? Action::ToggleMute : Action::None;
            }
            if (volAmbientPress) {
                volAmbientPress = false;
                popupTimer = PopupDuration;
                return !moved ? Action::ToggleAmbient : Action::None;
            }
            if (volNextPress) {
                volNextPress = false;
                popupTimer = PopupDuration;
                return !moved ? Action::NextJukeTrack : Action::None;
            }
            if (brightPress) {
                brightPress = false;
                if (!moved) {
                    const Popup nextP = (popup == Popup::Brightness) ? Popup::None : Popup::Brightness;
                    if (nextP != Popup::None && nextP != popup) popupAnim = 0.0f;
                    popup = nextP;
                    popupTimer = popup == Popup::None ? 0.0f : PopupDuration;
                }
                return Action::None;
            }
            if (soundPress) {
                soundPress = false;
                if (!moved && !soundLongSent) {
                    const Popup nextP = (popup == Popup::Volume) ? Popup::None : Popup::Volume;
                    if (nextP != Popup::None && nextP != popup) popupAnim = 0.0f;
                    popup = nextP;
                    popupTimer = popup == Popup::None ? 0.0f : PopupDuration;
                }
                return Action::None;
            }
            if (quietPress && !moved) {
                popup = Popup::None;
                return Action::ToggleQuiet;
            }
            if (settingsPress && !moved) {
                popup = Popup::None;
                settingsOpen = true;
                return Action::None;
            }
            if (clockPress) {
                clockPress = false;
                const bool wasBigClock = bigClockSwipeArmed;
                bigClockSwipeArmed = false;
                const int dx = end.x - start.x, dy = end.y - start.y;
                if (wasBigClock && std::abs(dx) >= 32 && std::abs(dx) > std::abs(dy)) {
                    // v29.0 Apple-Watch-style horizontal swipe right across BigClock switches watch faces smoothly!
                    return dx < 0 ? Action::CycleClockStyle : Action::CycleClockStylePrev;
                }
                if (!moved) {
                    if (curClockUncalibrated && !wasBigClock) {
                        // v43.2 One-tap direct jump from uncalibrated "点此校时" pill straight to Settings Tab 1 (Clock Calibration)!
                        popup = Popup::None;
                        popupTimer = 0.0f;
                        settingsOpen = true;
                        tab = 1;
                        resetClearCacheConfirm();
                        return Action::None;
                    }
                    const Popup nextP = (popup == Popup::Pomodoro) ? Popup::None : Popup::Pomodoro;
                    if (nextP != Popup::None && nextP != popup) popupAnim = 0.0f;
                    popup = nextP;
                    popupTimer = popup == Popup::None ? 0.0f : PopupDuration * 1.5f;
                }
                return Action::None;
            }
            if (bookBtnPress) {
                bookBtnPress = false;
                return Action::None;
            }
            if (hudPeekPress) {
                hudPeekPress = false;
                return !moved ? Action::PeekHud : Action::None;
            }
            if (pomoBtnPress) {
                pomoBtnPress = false;
                if (!moved) {
                    if (start.y >= 44 && start.y < 66) {
                        popupTimer = PopupDuration * 1.5f;
                        return Action::CycleClockStyle;
                    }
                    popup = Popup::None;
                    popupTimer = 0.0f;
                    if (start.y >= 66 && start.y <= 97) {
                        if (start.x < 134) return Action::StartPomo15;
                        if (start.x < 186) return Action::StartPomo25;
                        return Action::StartPomo45;
                    }
                    if (start.y > 97 && start.y <= 128) {
                        if (start.x < 160) return Action::StopPomo;
                        return Action::TogglePureViewQuick;
                    }
                    if (start.y > 128 && start.y <= 160) {
                        if (start.x < 160) return Action::SyncNetwork;
                        return Action::StartWifiPortal;
                    }
                    if (start.y > 160 && start.y <= 189) {
                        if (start.x < 160) return Action::StartLaserToy;
                        return Action::StartBreathing;
                    }
                    if (start.y > 189 && start.y <= 221) {
                        return Action::InstantSnap;
                    }
                }
                return Action::None;
            }
            if (dismissPress) {
                dismissPress = false;
                popup = Popup::None;
                popupTimer = 0.0f;
                return Action::None;
            }
            // v22.1 Handheld 8px left/right bezel palm-edge tap rejection (never blocks top bar, drags, or swipes!)
            const bool inPalmBezel = (start.x < 8 || start.x > W - 8);
            if (waterPress && !waterStir && !pinchSent && !inPalmBezel &&
                std::abs(end.x - start.x) < 16 && std::abs(end.y - start.y) < 16) return Action::Single;
            return Action::None;
        }
        emptySamples = 0;
        if (held) {
            end = *point;
            const int dx = end.x - start.x, dy = end.y - start.y;
            moved |= std::abs(dx) >= 10 || std::abs(dy) >= 10;
            if (waterPress && !pinchSent && (dx * dx + dy * dy) >= 22 * 22) {
                waterStir = true;
            }
            if (brightSliderPress) {
                popupTimer = PopupDuration;
                sliderVal = mapSlider(point->y, BrightTrackTop, BrightTrackBottom);
                return Action::BrightnessSlide;
            }
            if (volSliderPress) {
                popupTimer = PopupDuration;
                sliderVal = mapSlider(point->y, VolTrackTop, VolTrackBottom);
                return Action::VolumeSlide;
            }
            if (soundPress && !moved && !soundLongSent && nowMs - startedMs >= SoundLongPressMs) {
                soundLongSent = true;
                if (popup == Popup::Brightness) popup = Popup::None;
                else if (popup == Popup::Volume) popupTimer = PopupDuration;
                return Action::ToggleMute;
            }
            if (startedInSettings && settingsOpen && tab == 0 && shutdownBtnPress && !shutdownSent) {
                if (point->x < 224 || point->x > 316 || point->y < 76 || point->y > 128 ||
                    std::abs(dx) > 22 || std::abs(dy) > 20) {
                    resetTouchShutdown();
                } else {
                    const uint32_t heldMs = diffMs(nowMs, startedMs);
                    shutdownHoldFrac = std::min(1.0f, float(heldMs) / float(TouchShutdownHoldMs));
                    if (heldMs >= TouchShutdownHoldMs) {
                        shutdownSent = true;
                        shutdownBtnPress = false;
                        shutdownHoldFrac = 1.0f;
                        settingsOpen = false;
                        resetClearCacheConfirm();
                        return Action::TouchShutdown;
                    }
                }
                return Action::None;
            }
            // v29.3 Hold top-right Guide Book button >= 380ms -> jump straight into 22-Fish Quick-Jump Grid!
            if (bookBtnPress && !moved && nowMs - startedMs >= 380) {
                bookBtnPress = false;
                open = true;
                guideGrid = true;
                return Action::None;
            }
            if (startedInGuide && open && !guideGrid) {
                // v36.0 Free 360-deg + 2-axis 3D Fish Turntable: drag freely in X/Y with water-drag flick inertia!
                if (previewSpinPress) {
                    if (previewSpinActive || std::abs(dx) >= 6 || std::abs(dy) >= 10) {
                        previewSpinActive = true;
                        previewResetActive = false;
                        previewYawRad = wrapYawPi(spinStartYaw - float(dx) * 0.030f);
                        previewPitchRad = std::max(-0.52f, std::min(0.52f, spinStartPitch + float(dy) * 0.0095f));
                        const int ddx = point->x - lastSpinX;
                        const uint32_t dtSpin = diffMs(nowMs, lastSpinMs);
                        const uint32_t dtMs = (dtSpin > 0u && dtSpin < 2000u) ? dtSpin : 16u;
                        if (ddx != 0) {
                            const float dtDrag = std::max(0.012f, std::min(0.12f, float(dtMs) * 0.001f));
                            const float instVel = std::max(-9.5f, std::min(9.5f, (-float(ddx) * 0.030f) / dtDrag));
                            previewYawVel = previewYawVel * 0.45f + instVel * 0.55f;
                            lastSpinX = point->x;
                            lastSpinMs = nowMs;
                            lastSpinMoveMs = nowMs;
                        } else if (diffMs(nowMs, lastSpinMoveMs) > 65u) {
                            previewYawVel *= 0.5f;
                        }
                        const int8_t sec = yawQuadrant(previewYawRad);
                        if (sec != lastTickSector) {
                            lastTickSector = sec;
                            turntableTickPending = true;
                        }
                    }
                    return Action::None;
                }
                // Hold < or > nav pills >= 360ms for snappy continuous rapid page flipping across 25 pages!
                if (!dragging && !moved && start.y >= H - 37 && (start.x < 58 || start.x >= W - 58)) {
                    const uint32_t heldMs = nowMs - startedMs;
                    if (heldMs >= 360 && nowMs - lastRepeatMs >= 130) {
                        next(start.x < 58 ? -1 : 1);
                        lastRepeatMs = nowMs;
                        guideRepeated = true;
                    }
                    return Action::None;
                }
                if (dragging || (std::abs(dx) >= 6 && std::abs(dx) > std::abs(dy))) {
                    dragging = true;
                    visual = dragFrom - float(dx) / W;
                }
            }
            // Continuous Pinch-Sprinkle Feeding (also guarded against accidental palm rests on extreme 8px bezel!):
            // Hold still 340ms -> first pinch (3 pellets); keep holding -> every 350ms sprinkles 2 pellets right under fingertip!
            if (waterPress && !nightlightActive && !waterStir && !pinchSent &&
                start.x >= 8 && start.x <= W - 8 && nowMs - startedMs >= 340) {
                pinchSent = true;
                lastPinchTickMs = nowMs;
                return Action::Pinch;
            }
            if (waterPress && !nightlightActive && pinchSent && nowMs - lastPinchTickMs >= 350) {
                lastPinchTickMs = nowMs;
                return Action::PinchTick;
            }
            return Action::None;
        }
        held = true;
        start = end = *point;
        startedInDiag = diagOpen;
        startedInAlbum = !diagOpen && albumOpen;
        startedInGuide = !diagOpen && !albumOpen && open;
        startedInSettings = !diagOpen && !albumOpen && settingsOpen;
        startedMs = lastRepeatMs = nowMs;
        moved = waterStir = pinchSent = soundLongSent = guideRepeated = false;
        previewSpinPress = previewSpinActive = false;
        resetTouchShutdown();
        brightPress = brightSliderPress = volSliderPress = volMutePress = volAmbientPress = volNextPress = false;
        soundPress = quietPress = settingsPress = clockPress = bigClockSwipeArmed = pomoBtnPress = hudPeekPress = waterPress = dismissPress = bookBtnPress = false;
        dragFrom = visual;

        if (startedInGuide && open && !guideGrid && selected < TotalSpeciesCount && curPageUnlocked &&
            point->x >= 166 && point->x <= 306 && point->y >= 40 && point->y <= 136) {
            previewSpinPress = true;
            previewSpinActive = false;
            previewResetActive = false;
            previewYawVel = 0.0f;
            spinStartYaw = previewYawRad;
            spinStartPitch = previewPitchRad;
            lastSpinX = point->x;
            lastSpinMs = nowMs;
            lastSpinMoveMs = nowMs;
            lastTickSector = yawQuadrant(previewYawRad);
            return Action::None;
        }

        if (startedInSettings && settingsOpen && tab == 0 &&
            point->x >= 236 && point->x <= 308 && point->y >= 86 && point->y <= 120) {
            shutdownBtnPress = true;
            shutdownSent = false;
            shutdownHoldFrac = 0.0f;
            return Action::None;
        }
        if (diagOpen || albumOpen || open || settingsOpen) return Action::None;

        // Unified 25x25 top-bar icon hitboxes (exact 6px gaps: Bright=18, Battery=49, Clock=144, Sound=239, Quiet=270, Guide=301).
        // When Pure Viewing Mode hides the HUD, tapping the top strip gently wakes the HUD for 6s without mis-triggering!
        const bool inTopBar = point->y < 42;
        if (hudHidden && popup != Popup::Brightness && popup != Popup::Volume && inTopBar) {
            if (clockVisible && point->x >= 72 && point->x <= 248) {
                clockPress = true;
                return Action::None;
            }
            hudPeekPress = true;
            return Action::None;
        }
        if (inTopBar && point->x >= 286) {
            popup = Popup::None;
            open = true;
            bookBtnPress = true;
            return Action::None;
        }
        if (inTopBar && point->x >= 255 && point->x < 286) {
            quietPress = true;
            return Action::None;
        }
        if (inTopBar && point->x >= 222 && point->x < 255) {
            soundPress = true;
            return Action::None;
        }
        if (inTopBar && point->x < 34) {
            brightPress = true;
            return Action::None;
        }
        if (inTopBar && point->x >= 34 && point->x < 66) {
            settingsPress = true;
            return Action::None;
        }
        // Fire on contact. Consume the release so holding never feeds or shoots twice.
        if (inTopBar && point->x >= CameraX - 13 && point->x < CameraX + 13) {
            popup = Popup::None;
            popupTimer = 0.0f;
            dismissPress = true;
            return Action::InstantSnap;
        }
        if (inTopBar && point->x >= 92 && point->x <= 220) {
            clockPress = true;
            return Action::None;
        }

        // Active popup hitboxes (Brightness, Volume, or Unified Clock/Weather/Pomodoro hub).
        if (popup == Popup::Pomodoro) {
            if (point->x >= 74 && point->x <= 246 && point->y >= 40 && point->y <= 222) {
                pomoBtnPress = true;
                popupTimer = PopupDuration * 1.6f;
                return Action::None;
            }
            dismissPress = true;
            return Action::None;
        }
        if (popup == Popup::Brightness) {
            if (point->x <= 48 && point->y >= 40 && point->y <= 212) {
                brightSliderPress = true;
                popupTimer = PopupDuration;
                sliderVal = mapSlider(point->y, BrightTrackTop, BrightTrackBottom);
                return Action::BrightnessSlide;
            }
            dismissPress = true;
            return Action::None;
        }
        if (popup == Popup::Volume) {
            if (point->x >= 210 && point->x <= 268 && point->y >= 40 && point->y <= 161) {
                volSliderPress = true;
                popupTimer = PopupDuration;
                sliderVal = mapSlider(point->y, VolTrackTop, VolTrackBottom);
                return Action::VolumeSlide;
            }
            if (point->x >= 210 && point->x <= 268 && point->y > 161 && point->y <= 189) {
                volMutePress = true;
                popupTimer = PopupDuration;
                return Action::None;
            }
            if (point->x >= 219 && point->x <= 268 && point->y > 189 && point->y <= 230) {
                volAmbientPress = true;
                popupTimer = PopupDuration;
                return Action::None;
            }
            if (jukeActive && point->x >= 166 && point->x <= 218 && point->y > 189 && point->y <= 230) {
                volNextPress = true;
                popupTimer = PopupDuration;
                return Action::None;
            }
            dismissPress = true;
            return Action::None;
        }
        // Minimalist Desk Big Clock: direct tap opens Clock/Menu popup; horizontal swipe switches among all 4 watch faces!
        if (bigClockActive && popup == Popup::None) {
            const bool hitClassic = point->x >= 84 && point->x <= 236 && point->y >= 42 && point->y <= 116;
            const bool hitAnalog = analogDialActive && point->x >= 102 && point->x <= 218 && point->y >= 46 && point->y <= 162;
            if (hitClassic || hitAnalog) {
                clockPress = true;
                bigClockSwipeArmed = true;
                return Action::None;
            }
        }
        // Bedside Micro-Nightlight: direct tap on the lower-right HH:MM corner clock opens Clock/Exit menu cleanly!
        if (nightlightActive && popup == Popup::None && point->x >= 234 && point->y >= 200) {
            clockPress = true;
            return Action::None;
        }

        waterPress = true;
        return Action::None;
    }

private:
    static constexpr float PopupDuration = 3.8f;
    static constexpr uint32_t SoundLongPressMs = 450;
    static constexpr uint32_t TouchShutdownHoldMs = 1800;
    static constexpr int BrightTrackTop = 54, BrightTrackBottom = 168;
    static constexpr int VolTrackTop = 52, VolTrackBottom = 142;

    static float mapSlider(int y, int topY, int bottomY) {
        const float v = float(bottomY - y) / float(bottomY - topY);
        return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    }

    TouchPoint start{}, end{};
    unsigned selected = 0;
    unsigned lastFishPage = 0;
    unsigned emptySamples = 0;
    uint32_t startedMs = 0, lastRepeatMs = 0, lastSampleMs = 0, lastPinchTickMs = 0;
    bool waterPress = false, waterStir = false, pinchSent = false, guideRepeated = false;
    bool brightPress = false, brightSliderPress = false;
    bool soundPress = false, soundLongSent = false;
    bool volSliderPress = false, volMutePress = false, volAmbientPress = false, volNextPress = false, jukeActive = false;
    bool quietPress = false, settingsPress = false, clockPress = false, bigClockSwipeArmed = false, pomoBtnPress = false, hudPeekPress = false, dismissPress = false, bookBtnPress = false;
    Popup popup = Popup::None;
    uint8_t tab = 0;
    uint8_t clearConfirmStage = 0;
    float clearConfirmTimer = 0.0f;
    bool storageFault = false, storageRepairArmed = false;
    float storageRepairTimer = 0.0f;
    bool shutdownBtnPress = false, shutdownSent = false;
    float shutdownHoldFrac = 0.0f;
    uint8_t charmSlot = 0;
    uint8_t scnTab = 0;
    uint8_t scnPropIdx = 0;
    int8_t wonderSlot = -1;
    float popupTimer = 0.0f;
    float popupAnim = 1.0f;
    float sliderVal = 0.5f;
    static float wrapYawPi(float a) {
        constexpr float Pi = 3.14159265f;
        constexpr float TwoPi = 6.28318530f;
        while (a > Pi) a -= TwoPi;
        while (a <= -Pi) a += TwoPi;
        return a;
    }
    static int8_t yawQuadrant(float yaw) {
        const int q = static_cast<int>(std::floor((yaw + 0.78539816f) / 1.57079633f));
        return static_cast<int8_t>(((q % 4) + 4) % 4);
    }
    static float previewReactDurationFor(unsigned sp) {
        if (sp == 6 || sp == 12 || sp == 13) return 2.6f; // Puffers: full balloon puff showcase
        if (sp == 20) return 2.2f;                         // Beluga: bow + bubble ring
        if (sp == 16 || sp == 17 || sp == 21) return 2.0f; // Octopus ink / Turtle tuck+soar / Seadragon shimmer
        if (sp == 0 || sp == 2 || sp == 5 || sp == 8 ||
            sp == 9 || sp == 10 || sp == 18 || sp == 19) return 1.9f; // Seahorse twirl / Boxfish / graceful 360 flourish
        if (sp == 1) return 1.8f;                          // Blue Tang Dory pause + zip
        return 1.6f;
    }
    void resetPreviewSpin() {
        previewYawRad = 0.0f;
        previewYawVel = 0.0f;
        previewPitchRad = 0.0f;
        spinStartYaw = 0.0f;
        spinStartPitch = 0.0f;
        lastSpinX = 0;
        lastSpinMs = 0;
        lastSpinMoveMs = 0;
        lastGuidePokeMs = 0;
        hasLastGuidePoke = false;
        lastTickSector = 0;
        previewSpinPress = false;
        previewSpinActive = false;
        previewResetActive = false;
        turntableTickPending = false;
    }

    float visual = 0, dragFrom = 0, previewReact = 0;
    float previewYawRad = 0.0f, previewYawVel = 0.0f, previewPitchRad = 0.0f, spinStartYaw = 0.0f, spinStartPitch = 0.0f;
    int lastSpinX = 0;
    uint32_t lastSpinMs = 0, lastSpinMoveMs = 0, lastGuidePokeMs = 0;
    bool hasLastGuidePoke = false;
    int8_t lastTickSector = 0;
    bool previewSpinPress = false, previewSpinActive = false, previewResetActive = false, turntableTickPending = false;
    bool dragging = false, moved = false;
    bool open = false, guideGrid = false, settingsOpen = false, albumOpen = false, albumSlide = false, albumConfirmDel = false, diagOpen = false;
    float albumDelTimer = 0.0f;
    uint8_t albumCountHint = 0xFF; // 0xFF = unspecified (back-compat for standalone tests)
    bool held = false, startedInGuide = false, startedInSettings = false, startedInAlbum = false, startedInDiag = false;
    bool curPageUnlocked = true, curCanCycleHat = true, curClockUncalibrated = false;

    Action finishAlbum() {
        if (!albumOpen) return Action::None;
        const int dx = end.x - start.x;
        const int dy = end.y - start.y;
        if (std::abs(dx) >= 34 && std::abs(dx) > std::abs(dy)) {
            resetAlbumDelete();
            return dx < 0 ? Action::AlbumNext : Action::AlbumPrev;
        }
        if (moved || std::abs(dx) >= 14 || std::abs(dy) >= 14) return Action::None;
        if (albumSlide) {
            albumSlide = false;
            return Action::AlbumToggleSlideshow;
        }
        if (start.x < 53 && start.y < 40) {
            albumOpen = false;
            albumSlide = false;
            resetAlbumDelete();
            return Action::AlbumClose;
        }
        if (start.x >= 53 && start.x <= 112 && start.y < 40) {
            resetAlbumDelete();
            if (albumCountHint <= 1u) return Action::None;
            albumSlide = true;
            return Action::AlbumToggleSlideshow;
        }
        if (start.x > 246 && start.y < 40) {
            if (albumCountHint == 0u) return Action::None;
            if (!albumConfirmDel) {
                albumConfirmDel = true;
                albumDelTimer = 4.0f;
                return Action::None;
            }
            resetAlbumDelete();
            return Action::AlbumDelete;
        }
        resetAlbumDelete();
        if (start.x < 72 && start.y >= 46) return Action::AlbumPrev;
        if (start.x > W - 72 && start.y >= 46) return Action::AlbumNext;
        return Action::None;
    }

    Action finishGuide() {
        if (!open) return Action::None;
        const int dx = end.x - start.x;
        const int dy = end.y - start.y;
        // v36.0 Release from 3D Fish Preview Turntable: flick coasts smoothly; hold stops at chosen angle;
        // short tap triggers species signature trick (and double-tap while rotated smoothly re-centers)!
        if (previewSpinPress) {
            const bool wasSpinning = previewSpinActive;
            previewSpinPress = false;
            previewSpinActive = false;
            if (wasSpinning) {
                if (diffMs(lastSampleMs, lastSpinMoveMs) > 90u) {
                    previewYawVel = 0.0f;
                }
                return Action::None;
            }
            if (!moved && std::abs(dx) < 10 && std::abs(dy) < 10 && selected < TotalSpeciesCount) {
                const bool didReset = (hasLastGuidePoke &&
                                       diffMs(lastSampleMs, lastGuidePokeMs) <= 420u &&
                                       (std::fabs(previewYawRad) > 0.25f || std::fabs(previewPitchRad) > 0.12f));
                if (didReset) {
                    previewResetActive = true;
                    previewYawVel = 0.0f;
                    previewReact = 0.0f; // Keep smooth re-center uninterrupted by poke animation!
                } else {
                    previewReact = previewReactDurationFor(selected);
                }
                lastGuidePokeMs = lastSampleMs;
                hasLastGuidePoke = true;
                return Action::GuidePoke;
            }
            return Action::None;
        }
        // v12.0 22-Fish One-Screen Quick-Jump Grid (6 columns x 4 rows, x=12..308, y=42..214)
        if (guideGrid) {
            if (moved || std::abs(dx) >= 14 || std::abs(dy) >= 14) return Action::None;
            if (start.x < 54 && start.y < 38) {
                guideGrid = false;
                return Action::None;
            }
            if (start.x >= 12 && start.x < 308 && start.y >= 42 && start.y < 214) {
                const int col = std::min(5, std::max(0, (start.x - 12) / 49));
                const int row = std::min(3, std::max(0, (start.y - 42) / 43));
                const int idx = row * 6 + col;
                if (idx >= 0 && idx < TotalSpeciesCount) {
                    setPage(unsigned(idx));
                    guideGrid = false;
                    previewReact = 0.0f;
                }
            }
            return Action::None;
        }
        if (std::abs(dx) >= 23 && std::abs(dx) > std::abs(dy)) {
            next(dx < 0 ? 1 : -1);
            return Action::None;
        }
        if (!moved && std::abs(dx) < 10 && std::abs(dy) < 10) {
            if (guideRepeated) { guideRepeated = false; return Action::None; }
            if (start.x < 43 && start.y < 42) close();
            else if (start.y < 38 && start.x >= 43 && start.x <= 243) {
                // Direct 1-tap 4-section header tabs: [图鉴] [奇遇] [挂件] [档案]!
                if (start.x < 93) setPage(lastFishPage);
                else if (start.x < 143) setPage(WonderScrapbookPage);
                else if (start.x < 193) setPage(CharmShelfPage);
                else setPage(ArchivePage);
                previewReact = 0.0f;
            }
            else if (start.y < 38 && start.x > 243) {
                // On Archive page (page 24), top-right pill opens the on-device Polaroid Photo Album!
                // On all other pages, it jumps straight to the next fish currently in the tank!
                if (selected == ArchivePage) {
                    albumOpen = true;
                    albumConfirmDel = false;
                    return Action::OpenAlbum;
                }
                return Action::GuideNextInTank;
            }
            else if (start.y >= H - 37 && start.x < 58) next(-1);
            else if (start.y >= H - 37 && start.x >= W - 58) next(1);
            else if (start.y >= H - 37 && start.x >= 96 && start.x <= W - 96 && selected < TotalSpeciesCount) {
                // Tap bottom-center page indicator pill ("3/22") -> open 22-fish 1-tap quick-jump grid!
                guideGrid = true;
                return Action::None;
            }
            else if (selected == WonderScrapbookPage) {
                // Top-right [★ 重温奇遇] replay button when a collected wonder is selected!
                if (start.x >= 210 && start.x <= 306 && start.y >= 42 && start.y <= 67) {
                    if (wonderSlot >= 0) return Action::ReplayWonder;
                    return Action::None;
                }
                // Full 9-Wonder 3 columns x 3 rows grid (slots 0..8 including BlueTears & Lanternfish!).
                if (start.y >= 68 && start.y <= 198 && start.x >= 16 && start.x <= 306) {
                    const int col = std::min(2, std::max(0, (start.x - 16) / 96));
                    const int row = (start.y - 68) / 42;
                    if (row >= 0 && row < 3) {
                        const int idx = row * 3 + col;
                        if (idx < WonderKindCount) {
                            wonderSlot = (wonderSlot == idx) ? -1 : int8_t(idx);
                        }
                    }
                }
            } else if (selected == CharmShelfPage) {
                // v27.0 Scenery Studio (3 sub-tabs: 伙伴 / 造景 / 挂件 + 随机搭配 + 每日随机 + 全部/留白/清空)
                if (start.y >= 43 && start.y <= 68) {
                    if (start.x >= 14 && start.x <= 78) { scnTab = 0; return Action::None; }
                    if (start.x >= 80 && start.x <= 144) { scnTab = 1; return Action::None; }
                    if (start.x >= 146 && start.x <= 210) { scnTab = 2; return Action::None; }
                    if (start.x >= 220 && start.x <= 306) return Action::RandomizeScenery;
                }
                if (start.y >= 70 && start.y <= 118) {
                    if (start.x >= 16 && start.x <= 156) {
                        if (scnTab == 2) { charmSlot = 1; return Action::SelectCharm; }
                        scnPropIdx = uint8_t(scnTab * 4u + 0u); return Action::ToggleSceneryProp;
                    }
                    if (start.x >= 164 && start.x <= 304) {
                        if (scnTab == 2) { charmSlot = 2; return Action::SelectCharm; }
                        scnPropIdx = uint8_t(scnTab * 4u + 1u); return Action::ToggleSceneryProp;
                    }
                }
                if (start.y >= 122 && start.y <= 170) {
                    if (start.x >= 16 && start.x <= 156) {
                        if (scnTab == 2) { charmSlot = 3; return Action::SelectCharm; }
                        scnPropIdx = uint8_t(scnTab * 4u + 2u); return Action::ToggleSceneryProp;
                    }
                    if (start.x >= 164 && start.x <= 304) {
                        if (scnTab == 2) { charmSlot = 4; return Action::SelectCharm; }
                        scnPropIdx = uint8_t(scnTab * 4u + 3u); return Action::ToggleSceneryProp;
                    }
                }
                if (start.y >= 174 && start.y <= 200) {
                    if (start.x >= 16 && start.x <= 164) return Action::ToggleDailyScenery;
                    if (start.x >= 170 && start.x <= 304) {
                        if (scnTab == 2) { charmSlot = 0; return Action::SelectCharm; }
                        return Action::ToggleAllScenery;
                    }
                }
            } else if (selected < TotalSpeciesCount) {
                if (curPageUnlocked && curCanCycleHat && start.x >= 94 && start.x <= 165 && start.y >= 76 && start.y <= 98) {
                    previewReact = 1.15f;
                    return Action::GuideCycleHat;
                } else if (curPageUnlocked && start.x >= 16 && start.x <= 96 && start.y >= 110 && start.y <= 136) {
                    return Action::GuideInvite;
                } else if (curPageUnlocked && start.x >= 97 && start.x <= 164 && start.y >= 110 && start.y <= 136) {
                    return Action::GuidePin;
                } else if (!curPageUnlocked && start.x >= 165 && start.x <= 306 && start.y >= 40 && start.y <= 136) {
                    // Tapping a locked Mystery Card silhouette triggers gentle shimmer & audio hint without spinning!
                    previewReact = 0.85f;
                    return Action::GuidePoke;
                }
            }
        }
        return Action::None;
    }

    Action finishSettings() {
        if (!settingsOpen) return Action::None;
        if (moved || std::abs(end.x - start.x) >= 12 || std::abs(end.y - start.y) >= 12) return Action::None;
        if (start.x < 54 && start.y < 49) { settingsOpen = false; resetClearCacheConfirm(); resetStorageRepairConfirm(); return Action::None; }
        // Settings tabs and park launcher
        if (start.y < 38) {
            if (start.x >= 56 && start.x <= 123) { tab = 0; resetClearCacheConfirm(); resetStorageRepairConfirm(); return Action::None; }
            if (start.x >= 124 && start.x <= 193) { tab = 1; resetClearCacheConfirm(); resetStorageRepairConfirm(); return Action::None; }
            if (start.x >= 194 && start.x <= 271) { tab = 2; resetClearCacheConfirm(); resetStorageRepairConfirm(); return Action::None; }
            if (start.x >= 272) { resetClearCacheConfirm(); resetStorageRepairConfirm(); return Action::OpenPark; }
            return Action::None;
        }
        if (tab == 0) {
            // v43.9 (B05): Compact Wake Policy pill right under battery gauge (x=242..306, y=66..85)!
            if (start.y >= 66 && start.y <= 85 && start.x >= 242 && start.x <= 306) {
                resetClearCacheConfirm();
                return Action::CycleWakePolicy;
            }
            // Tab 0 Card 1 Power Action: Short-tap [息屏] right under battery gauge (x=191..235, y=86..120)
            if (start.y >= 86 && start.y <= 120 && start.x >= 191 && start.x <= 235) {
                settingsOpen = false;
                resetClearCacheConfirm();
                return Action::SleepScreen;
            }
            // Tab 0 (鱼缸声画): Row 0 = 背景 + 套装, Row 1 = 声景, Row 2 = 表盘 + 纯净观赏, Row 3 = 安静 + 天气
            if (start.y >= 128 && start.y < 151) {
                if (start.x >= 20 && start.x <= 158) return Action::CycleTheme;
                if (start.x >= 160 && start.x <= 306) return Action::CycleEcoPreset;
            }
            if (start.y >= 173 && start.y < 195) {
                if (start.x >= 20 && start.x <= 142) return Action::CycleClockStyle;
                if (start.x >= 146 && start.x <= 306) return Action::CyclePureView;
            }
            if (start.y >= 195 && start.y < 219) {
                if (start.x >= 20 && start.x <= 158) return Action::ToggleQuiet;
                if (start.x >= 160 && start.x <= 306) return Action::CycleWeatherMode;
            }
            if (start.x >= 20 && start.x <= 306) {
                if (start.y >= 151 && start.y < 173) {
                    if (jukeActive && start.x >= 253) return Action::NextJukeTrack;
                    return Action::ToggleAmbient;
                }
            }
        } else if (tab == 1) {
            // Tab 1 (时间电源): Clock calibration card (y=41..123) + Time/Power/Mist toggles (y=128..219)
            if (start.y >= 46 && start.y <= 80) {
                if (start.x >= 194 && start.x <= 245) return Action::SaveClockTime;
                if (start.x >= 247 && start.x <= 306) return Action::SyncNetwork;
            }
            if (start.y >= 82 && start.y <= 120) {
                if (start.x >= 20 && start.x <= 78) return Action::ClockHourDec;
                if (start.x >= 80 && start.x <= 140) return Action::ClockHourInc;
                if (start.x >= 174 && start.x <= 232) return Action::ClockMinDec;
                if (start.x >= 234 && start.x <= 296) return Action::ClockMinInc;
            }
            if (start.y >= 128 && start.y < 151) {
                if (start.x >= 20 && start.x <= 158) return Action::ToggleAutoDim;
                if (start.x >= 160 && start.x <= 306) return Action::ToggleAutoDay;
            }
            if (start.y >= 151 && start.y < 173) {
                if (start.x >= 20 && start.x <= 158) return Action::ToggleHourlyChime;
                if (start.x >= 160 && start.x <= 306) return Action::ToggleBubbleClock;
            }
            if (start.y >= 173 && start.y < 195) {
                if (start.x >= 20 && start.x <= 158) return Action::CycleAlarm;
                if (start.x >= 160 && start.x <= 306) return Action::CycleAutoSleep;
            }
            if (start.y >= 195 && start.y < 219) {
                if (start.x >= 20 && start.x <= 158) return Action::ToggleGlassMist;
                if (start.x >= 160 && start.x <= 306) return Action::CycleHydrate;
            }
        } else {
            // Tab 2 (更多管理): Card 1 = Randomize Tank + Default Layout + Diagnostics + Phone Studio; Card 2 = 3-Step Soft Cache Reset!
            if (start.y >= 44 && start.y <= 78 && start.x >= 132 && start.x <= 207) {
                resetClearCacheConfirm();
                resetStorageRepairConfirm();
                diagOpen = true;
                return Action::OpenDiagnostics;
            }
            if (start.y >= 44 && start.y <= 78 && start.x >= 208 && start.x <= 306) {
                resetClearCacheConfirm();
                resetStorageRepairConfirm();
                settingsOpen = false;
                return Action::StartPhoneStudio;
            }
            if (start.y >= 84 && start.y <= 120) {
                if (start.x >= 18 && start.x <= 208) {
                    resetClearCacheConfirm();
                    resetStorageRepairConfirm();
                    settingsOpen = false;
                    return Action::RandomizeTank;
                }
                if (start.x >= 210 && start.x <= 304) {
                    resetClearCacheConfirm();
                    resetStorageRepairConfirm();
                    settingsOpen = false;
                    return Action::ResetDefaultLayout;
                }
            }
            if (start.y >= 176 && start.y <= 214 && start.x >= 20 && start.x <= 300) {
                if (storageFault) {
                    if (!storageRepairArmed) {
                        return Action::StorageRepairRetry;
                    }
                    resetStorageRepairConfirm();
                    settingsOpen = false;
                    return Action::StorageRepairFormat;
                }
                if (clearConfirmStage == 0) {
                    clearConfirmStage = 1;
                    clearConfirmTimer = 4.0f;
                    return Action::None;
                }
                if (clearConfirmStage == 1) {
                    clearConfirmStage = 2;
                    clearConfirmTimer = 4.0f;
                    return Action::None;
                }
                resetClearCacheConfirm();
                settingsOpen = false;
                return Action::ClearCacheConfirmed;
            }
            // Any tap outside the action button immediately disarms confirmation!
            resetClearCacheConfirm();
            resetStorageRepairConfirm();
        }
        return Action::None;
    }
};

void drawAquarium(uint16_t *pixels, const Scene &scene, const PowerStatus *power = nullptr,
                  FishGuide::Popup activePopup = FishGuide::Popup::None,
                  FishGuide::PressedBtn pressedBtn = FishGuide::PressedBtn::None,
                  float pinchCharge = 0.0f, int pinchX = 0, int pinchY = 0, bool pinchActive = false,
                  float popupEase = 1.0f, bool skipSceneDraw = false);
void drawFishGuide(uint16_t *pixels, unsigned page, float time, float position = -999,
                   const Scene *scene = nullptr, float previewReact = 0, int8_t selectedWonder = -1,
                   uint8_t albumCount = 0, bool gridOpen = false, uint8_t sceneryTab = 0,
                   float previewYaw = 0.0f, float previewPitch = 0.0f, bool previewSpinning = false);
void drawPolaroidAlbum(uint16_t *pixels, const PolaroidAlbumView &view, float time);
void drawDiagnosticsCard(uint16_t *pixels, const HardwareDiagView &diag, float time);
void drawBootProgressScreen(uint16_t *pixels, float progress, uint8_t stage, const Scene *scene = nullptr);
void drawSettingsMenu(uint16_t *pixels, const Scene &scene, const PowerStatus &power,
                      uint8_t tab = 0, int editClockMin = -1,
                      uint8_t clearConfirmStage = 0, float clearConfirmFrac = 0.0f,
                      float shutdownHold = 0.0f, uint8_t wakePolicy = 1,
                      bool storageFault = false, uint8_t storageRepairStage = 0,
                      float storageRepairFrac = 0.0f);
uint8_t pickShutdownSpecies(const Scene *scene, uint32_t seed = 0u);
void drawShutdownAnimation(uint16_t *pixels, float progress, float time, const Scene *scene = nullptr,
                           int8_t overrideSpecies = -1);
void drawPowerHoldOverlay(uint16_t *pixels, float shutdownHold);
void drawSyncingOverlay(uint16_t *pixels, float time);
void drawWifiPortalOverlay(uint16_t *pixels, float time);
enum class StudioNetwork : uint8_t { Connecting, Lan, Hotspot, Unavailable };
constexpr char StudioPassword[] = "12345678";
const char *phoneStudioSsid();
void drawPhoneStudioOverlay(uint16_t *pixels, float time, const char *ip, StudioNetwork mode);
}
