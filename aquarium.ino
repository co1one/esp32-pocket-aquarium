#include <Arduino.h>
#include <new>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_random.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <esp_task_wdt.h>
#include "Display_ST7789.h"
#include "Touch_CST3530.h"
#include "src/scene.h"
#include "src/daylight.h"
#include "src/fish_guide.h"
#include "src/grass_drag.h"
#include "src/progress_state.h"
#include "src/motion.h"
#include "src/qmi_motion.h"
#include "src/audio_pcm5101.h"
#include "src/power_manager.h"
#include "src/wifi_weather.h"
#include "src/phone_studio.h"
#include "src/polaroid_store.h"

static aquarium::Scene scene;
static aquarium::FishGuide guide;
static aquarium::AquariumDragGesture dragGesture;
static aquarium::Pcm5101Audio audio;
static aquarium::PowerManager power;
static aquarium::TouchDoubleTapWake touchWake;
static bool audioReady;
static uint32_t criticalBatSinceMs;
static Preferences progressStore;
static bool progressReady;
static uint8_t appliedBrightness;
static float smoothBrightness = 0.0f;
static uint16_t appliedDuty10 = 0xFFFFu;
static bool brightnessSlidingNow = false;
static uint32_t screenOffSinceMs = 0;
static uint32_t lightSleepDeferUntilMs = 0;
static uint8_t lastVolCueStep = 255;
static uint32_t lastVolCueMs = 0;
static bool progressDirty;
static uint32_t recordedMeals;
static uint32_t lastSaveMs;
static uint16_t *frame;
static uint16_t *presentFrame;
static uint16_t *fadeFrame;
static uint8_t uiFadeStep = 0; // 0=idle, 1..6 = silky 0.19s cross-fade between Guide/Settings/Themes!
static uint8_t lastUiScreenKey = 0;
static constexpr int PolaroidGalleryCap = aquarium::PolaroidGalleryCap;
static aquarium::PolaroidFlashStore polaroidStore;
static aquarium::AudioFlashStore audioStore;
static uint8_t *jukePsramBuf = nullptr;
static uint8_t *sfxPsramBuf = nullptr;
static uint8_t jukeTrackIdx = 0;
static uint8_t savedJukeTrackIdx = 255;
static bool jukeLoaded = false;
static bool jukeIsCustom = false;
static bool jukeAlarmLoaded = false;
static volatile bool audioBakerRunning = false;
static volatile bool audioPackReadyFlag = false;

static void loadJukeboxTrackNow(uint8_t idx, bool showBanner = false) {
  if (!jukePsramBuf || !audioStore.isReady() || audioBakerRunning) return;
  audio.stopJukeboxClip();
  jukeLoaded = false;
  jukeAlarmLoaded = false;
  uint8_t sel = uint8_t(idx % 6u);
  if (sel >= 3u && !audioStore.hasCustomBgmSlot(uint8_t(sel - 3u))) sel = 0u;
  bool isCust = false;
  const size_t n = audioStore.loadJukeboxTrack(sel, jukePsramBuf, aquarium::AudioFlashStore::MaxTrackBytes, isCust);
  if (n > 0) {
    jukeTrackIdx = sel;
    jukeIsCustom = isCust;
    jukeLoaded = true;
    audio.setJukeboxClip(jukePsramBuf, n, true, 0.88f);
    if (showBanner) scene.showJukeboxTrackBanner(sel, isCust);
    if (progressReady && savedJukeTrackIdx != sel) {
      progressStore.putUChar("juke_tr", sel);
      savedJukeTrackIdx = sel;
    }
    Serial.printf("aquarium jukebox loaded track=%u custom=%d bytes=%u\n", unsigned(sel), isCust ? 1 : 0, unsigned(n));
  }
}

static void loadAlarmTrackNow() {
  if (!jukePsramBuf || !audioStore.isReady() || audioBakerRunning) return;
  audio.stopJukeboxClip();
  jukeLoaded = false;
  bool isCust = false;
  const size_t n = audioStore.loadAlarmTrack(jukePsramBuf, aquarium::AudioFlashStore::MaxTrackBytes, isCust);
  if (n > 0) {
    jukeAlarmLoaded = true;
    audio.setJukeboxForced(true);
    audio.setJukeboxClip(jukePsramBuf, n, true, 0.94f);
    Serial.printf("aquarium sunrise alarm audio loaded custom=%d bytes=%u\n", isCust ? 1 : 0, unsigned(n));
  }
}

static void playFfatSfxNow(uint8_t sfxIdx) {
  if (!sfxPsramBuf || !audioStore.isReady() || audioBakerRunning) return;
  if (sfxIdx == 3u && !audioStore.hasCustomGreet()) return; // Silent unless user uploaded custom voice greeting!
  audio.stopSfxClip();
  const size_t n = audioStore.loadGreetOrSfx(sfxIdx, sfxPsramBuf, aquarium::AudioFlashStore::MaxSfxBytes);
  if (n > 0) {
    audio.triggerSfxClip(sfxPsramBuf, n, 0.92f);
  }
}

static void audioBakerYield() {
  vTaskDelay(1);
}

static void audioBakerTask(void *) {
  uint8_t *scratch = static_cast<uint8_t *>(heap_caps_malloc(240000u, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (scratch) {
    const uint32_t t0 = millis();
    const bool ok = audioStore.ensureBuiltinPack(scratch, 240000u, &audioBakerYield);
    heap_caps_free(scratch);
    audioPackReadyFlag = ok;
    Serial.printf("aquarium FFat Hi-Fi audio pack baked ok=%d ms=%lu used=%uKB/%uKB\n",
                  ok ? 1 : 0, (unsigned long)(millis() - t0),
                  unsigned(audioStore.usedKb()), unsigned(audioStore.totalKb()));
  }
  audioBakerRunning = false;
  vTaskDelete(nullptr);
}
static uint16_t *polaroidGallery[PolaroidGalleryCap]{};
static aquarium::PolaroidMeta polaroidMetas[PolaroidGalleryCap]{};
static uint8_t polaroidGalleryCount = 0;
static uint8_t polaroidGalleryHead = 0;
static uint16_t polaroidTotalShots = 0;
static uint8_t albumIdx = 0;
static bool polaroidSnapCapturedThisShot = false;
static uint32_t lastManualBrightMs = 0;
static bool hasManualBright = false;
static uint16_t *bgCache;
static uint32_t *fishSpriteBuf;
static uint32_t *propSpriteBuf;
static uint32_t *activeFishSramBuf;
static uint32_t *hotPropSramBuf;

static void allocHotSramCaches() {
  if (!activeFishSramBuf) {
    activeFishSramBuf = static_cast<uint32_t *>(heap_caps_malloc(
        aquarium::Scene::ActiveFishSramPixels * sizeof(uint32_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (activeFishSramBuf) scene.setActiveFishSramCache(activeFishSramBuf, aquarium::Scene::ActiveFishSramPixels);
  }
  if (!hotPropSramBuf) {
    const size_t hotPx = aquarium::Scene::hotPropSramPixels();
    hotPropSramBuf = static_cast<uint32_t *>(heap_caps_malloc(
        hotPx * sizeof(uint32_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (hotPropSramBuf) scene.setHotPropSramCache(hotPropSramBuf, hotPx);
  }
}

static void releaseHotSramCaches() {
  scene.setActiveFishSramCache(nullptr, 0);
  scene.setHotPropSramCache(nullptr, 0);
  if (activeFishSramBuf) { heap_caps_free(activeFishSramBuf); activeFishSramBuf = nullptr; }
  if (hotPropSramBuf) { heap_caps_free(hotPropSramBuf); hotPropSramBuf = nullptr; }
}
static SemaphoreHandle_t lcdStartSem;
static SemaphoreHandle_t lcdDoneSem;
static bool lcdAsyncReady;
static volatile uint32_t lastLcdPushUs;
static uint32_t lastActivityMs;
static int editClockMin = -1;
static bool touchReady;
static bool imuReady;
static QmiMotion imu;
static aquarium::MotionInput motion;
static aquarium::ScreenAxes screenAxes;
static int8_t pendingRight;
static uint32_t touchEvents;
static uint32_t imuSamples;
static uint32_t shakeEvents;
static bool flipSlept = false;
static float ax, ay, az;
static float gx, gy, gz;
static uint32_t lastFrameUs;
static uint32_t lastClockMs;
static int rtcMinutes = -1;
static int savedLastClockMin = -1;
static aquarium::CalendarDate rtcDate{};
static char wifiSsid[40]{};
static char wifiPass[68]{};
static char wifiSsid2[40]{};
static char wifiPass2[68]{};
static bool pendingNetSync = false;
static bool netSyncInteractive = true;
static bool pendingWifiPortal = false;
static bool pendingPhoneStudio = false;
static bool pendingTouchSleep = false;
static bool pendingTouchShutdown = false;
static bool bootAutoSyncDone = false;
static bool bootRetrySyncDone = false;
static uint32_t lastNetSyncMs = 0;
static bool bootFadeActive = false;
static uint32_t bootFadeStartMs = 0;
static uint8_t bootFadeStartBrightness = 0;
static volatile bool bgNetSyncRunning = false;
static volatile bool bgNetSyncDone = false;
static volatile bool bgNetSyncCancel = false;
static aquarium::NetSyncResult bgNetSyncResult{};
static char bgNetSsid[40]{};
static char bgNetPass[68]{};
static char bgNetSsid2[40]{};
static char bgNetPass2[68]{};
static uint32_t bgNetTimeoutMs = 7000;
static volatile UBaseType_t bgNetMinStack = 0;
static bool wdtActive = false;
static uint8_t imuConsecFails = 0;
static inline void feedWdt() {
  if (wdtActive) esp_task_wdt_reset();
}
static uint32_t lastReportMs;
static uint32_t totalFrames;
static uint32_t sampleFrames;
static uint32_t renderTotalUs;
static uint32_t transferTotalUs;
static float diagFps = 0.0f;
static uint16_t diagRenderMs = 0;
static uint16_t diagSpiMs = 0;
static uint8_t fpsHistBuf[aquarium::HardwareDiagView::FpsHistCap]{};
static uint8_t fpsHistCount = 0;
static uint8_t fpsHistHead = 0;
static uint32_t lastFpsHistMs = 0;
static uint32_t fpsHistFrames = 0;
static uint32_t lastCritBatCueMs = 0;
static bool hasCritBatCue = false;
static int8_t lastUsbPowerState = -1;
static uint32_t albumSlideLastMs = 0;
static bool bootGreeted = false;
static constexpr uint32_t FrameIntervalUs = 20000;    // Up to 50 FPS via 80MHz SPI GDMA ping-pong pipeline!
static constexpr uint32_t EcoFrameIntervalUs = 66667; // ~15 FPS eco mode after 2 min idle on pure battery
static uint16_t workHistogram[101];

static bool cpuSleepClocked = false;
static void waitLcdIdle();
static void savePolaroidSnapshot(const uint16_t *src, bool persistFlash = true) {
  if (!src) return;
  const uint8_t physIdx = polaroidGalleryHead;
  uint16_t *dst = polaroidGallery[physIdx];
  if (!dst) return;
  memcpy(dst, src, aquarium::W * aquarium::H * sizeof(uint16_t));
  polaroidMetas[physIdx].year = rtcDate.valid() ? rtcDate.year : 0;
  polaroidMetas[physIdx].month = rtcDate.valid() ? rtcDate.month : 0;
  polaroidMetas[physIdx].day = rtcDate.valid() ? rtcDate.day : 0;
  polaroidMetas[physIdx].shotNum = persistFlash ? ++polaroidTotalShots : polaroidTotalShots;
  polaroidMetas[physIdx].valid = 1;
  polaroidGalleryHead = uint8_t((polaroidGalleryHead + 1) % PolaroidGalleryCap);
  if (polaroidGalleryCount < PolaroidGalleryCap) ++polaroidGalleryCount;
  if (persistFlash && polaroidStore.isReady()) {
    while (audioBakerRunning) delay(10);
    waitLcdIdle();
    const bool ok = polaroidStore.saveSlot(physIdx, dst, polaroidMetas, polaroidGalleryCount, polaroidGalleryHead, polaroidTotalShots);
    Serial.printf("aquarium polaroid saved slot=%u count=%u shot=#%u ffat=%d\n",
                  unsigned(physIdx), unsigned(polaroidGalleryCount), unsigned(polaroidTotalShots), ok ? 1 : 0);
  }
}
static int polaroidPhysicalIndex(int newestSlot) {
  if (polaroidGalleryCount == 0 || newestSlot < 0 || newestSlot >= polaroidGalleryCount) return -1;
  return (int(polaroidGalleryHead) + PolaroidGalleryCap - 1 - newestSlot) % PolaroidGalleryCap;
}
static const uint16_t *getPolaroidSlot(int slot) {
  const int idx = polaroidPhysicalIndex(slot);
  return idx >= 0 ? polaroidGallery[idx] : nullptr;
}
static aquarium::PolaroidMeta getPolaroidMeta(int slot) {
  const int idx = polaroidPhysicalIndex(slot);
  return idx >= 0 ? polaroidMetas[idx] : aquarium::PolaroidMeta{};
}
static void deletePolaroidSlot(uint8_t newestSlot) {
  if (polaroidGalleryCount == 0 || newestSlot >= polaroidGalleryCount) return;
  const int dropPhys = polaroidPhysicalIndex(int(newestSlot));
  if (dropPhys < 0) return;
  // Compact remaining valid photos in chronological order (oldest -> newest)
  int keepPhys[PolaroidGalleryCap]{};
  int keepCnt = 0;
  for (int k = 0; k < polaroidGalleryCount; ++k) {
    const int p = (int(polaroidGalleryHead) + PolaroidGalleryCap - int(polaroidGalleryCount) + k) % PolaroidGalleryCap;
    if (p != dropPhys && polaroidMetas[p].valid) keepPhys[keepCnt++] = p;
  }
  uint16_t *newPtrs[PolaroidGalleryCap]{};
  aquarium::PolaroidMeta newMetas[PolaroidGalleryCap]{};
  for (int i = 0; i < keepCnt; ++i) {
    newPtrs[i] = polaroidGallery[keepPhys[i]];
    newMetas[i] = polaroidMetas[keepPhys[i]];
  }
  int nextFree = keepCnt;
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    bool used = false;
    for (int j = 0; j < keepCnt; ++j) if (keepPhys[j] == i) { used = true; break; }
    if (!used && nextFree < PolaroidGalleryCap) {
      newPtrs[nextFree] = polaroidGallery[i];
      newMetas[nextFree] = {};
      ++nextFree;
    }
  }
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    polaroidGallery[i] = newPtrs[i];
    polaroidMetas[i] = newMetas[i];
  }
  polaroidGalleryCount = uint8_t(keepCnt);
  polaroidGalleryHead = uint8_t(keepCnt % PolaroidGalleryCap);
  if (albumIdx >= polaroidGalleryCount && polaroidGalleryCount > 0) albumIdx = polaroidGalleryCount - 1;
  if (polaroidStore.isReady()) {
    waitLcdIdle();
    polaroidStore.rewriteAll(polaroidGallery, polaroidMetas, polaroidGalleryCount, polaroidGalleryHead, polaroidTotalShots);
  }
  Serial.printf("aquarium polaroid deleted remaining=%u\n", unsigned(polaroidGalleryCount));
}
static uint32_t currentCpuMhz = 240u;
static void enterSleepCpuClock() {
  if (!cpuSleepClocked) {
    if (currentCpuMhz != 80u) {
      setCpuFrequencyMhz(80); // Drop ESP32-S3 -> 80MHz while ScreenOff/Standby to extend pure-battery runtime!
      currentCpuMhz = 80u;
    }
    cpuSleepClocked = true;
  }
}
static void setActiveCpuClockMhz(uint32_t targetMhz) {
  if (cpuSleepClocked) return;
  if (targetMhz != 80u && targetMhz != 160u && targetMhz != 240u) targetMhz = 240u;
  if (currentCpuMhz != targetMhz) {
    setCpuFrequencyMhz(targetMhz);
    currentCpuMhz = targetMhz;
  }
}
static void restoreActiveCpuClock() {
  if (cpuSleepClocked || currentCpuMhz != 240u) {
    setCpuFrequencyMhz(240);
    currentCpuMhz = 240u;
    cpuSleepClocked = false;
  }
}

static void lcdDisplayTask(void *) {
  for (;;) {
    if (xSemaphoreTake(lcdStartSem, portMAX_DELAY) == pdTRUE) {
      const uint32_t t0 = micros();
      LCD_DrawLandscape(presentFrame);
      lastLcdPushUs = micros() - t0;
      xSemaphoreGive(lcdDoneSem);
    }
  }
}

static void waitLcdIdle() {
  if (!lcdAsyncReady) return;
  xSemaphoreTake(lcdDoneSem, portMAX_DELAY);
  xSemaphoreGive(lcdDoneSem);
}

static bool frameZeroCopySwap = false;
static uint32_t submitFrameAsync() {
  const uint32_t t0 = micros();
  if (lcdAsyncReady && presentFrame) {
    xSemaphoreTake(lcdDoneSem, portMAX_DELAY);
    if (frameZeroCopySwap) {
      // Zero-copy 3-cycle pointer swap between two equal-speed PSRAM framebuffers (eliminates 4.04 ms memcpy every frame!).
      uint16_t *tmp = frame;
      frame = presentFrame;
      presentFrame = tmp;
    } else {
      memcpy(presentFrame, frame, aquarium::W * aquarium::H * sizeof(uint16_t));
    }
    xSemaphoreGive(lcdStartSem);
    return micros() - t0;
  }
  LCD_DrawLandscape(frame);
  const uint32_t dt = micros() - t0;
  lastLcdPushUs = dt;
  return dt;
}

static void fadeBacklight(uint8_t from, uint8_t to, uint16_t durationMs = 320) {
  constexpr int Steps = 24;
  const uint16_t stepMs = std::max<uint16_t>(5, durationMs / Steps);
  for (int i = 1; i <= Steps; ++i) {
    const float t = float(i) / float(Steps);
    const float eased = 0.5f - 0.5f * cosf(t * 3.1415926f);
    const float val = float(from) + (float(to) - float(from)) * eased;
    Set_Backlight_Fine(val);
    delay(stepMs);
  }
  Set_Backlight_Fine(float(to));
  smoothBrightness = float(to);
  appliedBrightness = to;
  appliedDuty10 = aquarium::perceptualBacklightDuty10Bit(smoothBrightness);
}

static void reportRuntime(uint32_t nowMs) {
  const uint32_t elapsed = nowMs - lastReportMs;
  if (elapsed < 5000) return;

  const uint32_t threshold = (sampleFrames * 95 + 99) / 100;
  uint32_t p95Bucket = 0;
  uint32_t counted = 0;
  while (counted < threshold && p95Bucket < 100) {
    counted += workHistogram[p95Bucket++];
  }
  unsigned sheltered = 0;
  unsigned grass = 0, peeking = 0;
  for (unsigned i = 0; i < scene.fishCount(); ++i) {
    const auto &fish = scene.fish[i];
    sheltered += fish.activity == aquarium::FishActivity::Hidden;
    grass += fish.activity == aquarium::FishActivity::HiddenGrass;
    peeking += fish.activity == aquarium::FishActivity::PeekGrass;
  }
  const auto pwr = power.status();
  diagFps = static_cast<float>(sampleFrames * 1000.0 / elapsed);
  diagRenderMs = static_cast<uint16_t>((sampleFrames ? renderTotalUs / sampleFrames : 0) / 1000u);
  diagSpiMs = static_cast<uint16_t>(lastLcdPushUs / 1000u);
  Serial.printf(
      "aquarium uptime_ms=%lu frames=%lu fps=%.2f render_avg_us=%lu "
      "lcd_sync_us=%lu lcd_spi_us=%lu async=%d work_p95_ms%s%lu heap=%u psram_free=%u touch=%s taps=%lu rtc_min=%d date=%04u-%02u-%02u days=%u temp=%d weather=%u imu_samples=%lu shakes=%lu accel=%.2f,%.2f,%.2f tilt=%.2f,%.2f fish=%u babies=%u sheltered=%u grass=%u peeking=%u quiet=%d muted=%d vol=%u ambient=%d theme=%u air=%u alarm=%d pomo=%u wonder=%u brightness=%u vbat=%.2fV pct=%d usb=%d pmode=%u\n",
      (unsigned long)nowMs, (unsigned long)totalFrames, sampleFrames * 1000.0 / elapsed,
      (unsigned long)(sampleFrames ? renderTotalUs / sampleFrames : 0),
      (unsigned long)(sampleFrames ? transferTotalUs / sampleFrames : 0),
      (unsigned long)lastLcdPushUs, lcdAsyncReady ? 1 : 0,
      counted < threshold ? ">=" : "<=", (unsigned long)p95Bucket,
      ESP.getFreeHeap(), ESP.getFreePsram(), touchReady ? "CST3530" : "unavailable",
      (unsigned long)touchEvents, rtcMinutes,
      unsigned(rtcDate.year), unsigned(rtcDate.month), unsigned(rtcDate.day),
      unsigned(scene.companionDays), int(scene.realTemperatureC()),
      static_cast<unsigned>(scene.liveWeatherKind()),
      (unsigned long)imuSamples,
      (unsigned long)shakeEvents, ax, ay, az, motion.tiltX(), motion.tiltY(),
      scene.fishCount(), scene.activeBabies(), sheltered, grass, peeking, scene.isQuiet(), scene.isMuted(), scene.volume(), scene.isAmbientSound(),
      static_cast<unsigned>(scene.theme()), unsigned(scene.airStoneLevel()), scene.isAlarmEnabled() ? 1 : 0,
      unsigned(scene.pomodoroRemainingSec()),
      static_cast<unsigned>(scene.activeWonder()), appliedBrightness,
      pwr.voltage, int(pwr.percent), pwr.usbPowered ? 1 : 0, static_cast<unsigned>(power.currentMode()));
  lastReportMs = nowMs;
  sampleFrames = renderTotalUs = transferTotalUs = 0;
  memset(workHistogram, 0, sizeof(workHistogram));
}

static void performSoftCacheReset();

static void pollTouch() {
  if (!touchReady) return;
  // Touch2_Get_XY consumes the current report. An I2C error is not a release.
  if (!Touch2_Read_Data()) return;
  uint16_t rawX, rawY;
  uint8_t points = 0;
  const bool pressed = Touch2_Get_XY(&rawX, &rawY, nullptr, &points, 1);
  aquarium::TouchPoint location{};
  if (pressed && !aquarium::landscapeTouch(rawX, rawY, location)) return;
  if (pressed) lastActivityMs = millis();
  if (pressed && scene.isAlarmRinging()) {
    scene.dismissAlarm();
    Serial.println("aquarium sunrise alarm dismissed by touch");
    return;
  }
  const bool wasOpen = guide.opened();
  const bool wasSettings = guide.settingsOpened();
  const unsigned oldPage = guide.page();
  const uint8_t oldScnTab = guide.sceneryTab();
  const uint8_t oldSetTab = guide.settingsTab();
  const bool oldGrid = guide.guideGridOpened();
  const bool wasCapturingShelter = dragGesture.captured();
  const uint32_t nowMs = millis();
  if (dragGesture.sample(scene, pressed ? &location : nullptr, !guide.overlayOpen(), nowMs)) {
    scene.endStir();
    if (dragGesture.consumeClamLongPress()) {
      scene.triggerMusicBubbles();
      Serial.println("aquarium clam music bubbles triggered!");
    }
    if (dragGesture.consumeCaveLongPress()) {
      scene.startHideSeekGame();
      Serial.printf("aquarium hide-and-seek started hidden=%u\n", unsigned(scene.hideSeekTotalCount()));
    }
    if (dragGesture.consumeCrabLongPress()) {
      const uint8_t st = scene.cycleCrabHat();
      Serial.printf("aquarium crab hat cycled style=%u\n", unsigned(st));
    }
    aquarium::AquariumDragGesture::Target tapWhich{};
    aquarium::TouchPoint propTap{};
    if (dragGesture.consumePropTap(tapWhich, propTap)) {
      using T = aquarium::AquariumDragGesture::Target;
      bool chimeProp = false;
      if (tapWhich == T::Cave && scene.tapCave(propTap.x, propTap.y)) {
        chimeProp = true;
        Serial.printf("aquarium cave knocked peek=%d\n", scene.isCavePeeking());
      } else if (tapWhich == T::Clam && scene.tapClam(propTap.x, propTap.y)) {
        chimeProp = true;
        Serial.println("aquarium clam tapped");
      } else if (tapWhich == T::Anemone && scene.tapAnemone(propTap.x, propTap.y)) {
        chimeProp = true;
        Serial.println("aquarium anemone tapped");
      } else if (tapWhich == T::Crab && scene.tapCrab(propTap.x, propTap.y)) {
        Serial.println("aquarium crab tapped");
      } else if (tapWhich == T::Charm && scene.tapCharm(propTap.x, propTap.y)) {
        chimeProp = true;
        Serial.println("aquarium charm tapped");
      } else if (tapWhich == T::Chest && scene.tapChest(propTap.x, propTap.y)) {
        chimeProp = true;
        Serial.println("aquarium treasure chest tapped");
      } else if (tapWhich == T::AirStone && scene.tapAirStone(propTap.x, propTap.y)) {
        chimeProp = true;
        if (progressReady) progressStore.putUChar("air_m", scene.airStoneLevel());
        Serial.printf("aquarium air stone tapped mode=%u\n", unsigned(scene.airStoneLevel()));
      } else if (tapWhich == T::Snail && scene.tapSnail(propTap.x, propTap.y)) {
        Serial.println("aquarium snail tapped");
      }
      if (chimeProp) scene.playWindChimeAt(propTap.x, propTap.y);
    }
    if (!wasCapturingShelter && dragGesture.captured()) {
      Serial.println(dragGesture.dragging()
          ? "prop/shelter drag started; release to settle"
          : "prop/shelter touch captured; move to drag");
    }
    return;
  }
  using Action = aquarium::FishGuide::Action;
  const uint8_t prevClearStage = guide.clearCacheStage();
  const Action action = guide.sample(pressed ? &location : nullptr, millis(),
                                     !scene.hudVisible(), scene.clockPillVisible(),
                                     scene.pureView() == aquarium::PureViewMode::BigClock,
                                     scene.ambientMode() == aquarium::AmbientMode::Jukebox,
                                     scene.bigClockStyle() == aquarium::BigClockStyle::AnalogDial,
                                     scene.isNightlightMode());
  if (guide.clearCacheStage() > prevClearStage && !scene.isMuted() && scene.volume() > 0) {
    audio.play(guide.clearCacheStage() >= 2 ? aquarium::SoundEvent::CrabShy : aquarium::SoundEvent::TapWater);
  }
  if (pressed && scene.pureView() != aquarium::PureViewMode::Off &&
      (guide.activePopup() == aquarium::FishGuide::Popup::Brightness ||
       guide.activePopup() == aquarium::FishGuide::Popup::Volume ||
       (location.y < 42 && scene.hudVisible()))) {
    scene.peekHud(6.0f);
  }
  if (!wasSettings && guide.settingsOpened()) {
    editClockMin = scene.currentClockMinutes() >= 0 ? scene.currentClockMinutes()
                 : (savedLastClockMin >= 0 ? savedLastClockMin : 12 * 60);
  }
  if (guide.stirringWater()) {
    const auto pos = guide.touchPosition();
    scene.stirWater(pos.x, pos.y);
  } else {
    scene.endStir();
  }
  if (action == Action::BrightnessSlide) {
    bootFadeActive = false;
    brightnessSlidingNow = true;
    lastManualBrightMs = nowMs;
    hasManualBright = true;
    scene.setBrightnessNormalized(guide.sliderNormalized());
  } else if (action == Action::BrightnessSlideEnd) {
    lastManualBrightMs = nowMs;
    hasManualBright = true;
    if (progressReady) {
      progressStore.putUChar("day_bright", scene.dayBrightnessValue());
      progressStore.putUChar("night_bright", scene.nightBrightnessValue());
    }
    Serial.printf("aquarium brightness popup saved day=%u night=%u active=%u\n",
                  scene.dayBrightnessValue(), scene.nightBrightnessValue(), scene.brightness());
  } else if (action == Action::VolumeSlide) {
    const uint8_t pct = static_cast<uint8_t>(guide.sliderNormalized() * 100.0f + 0.5f);
    const uint8_t volNow = pct <= 2 ? 0 : pct;
    scene.setVolume(volNow);
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    // v22.0 Real-time gentle water-droplet loudness preview as you slide (every >=12% step, >=170ms)!
    if (!scene.isMuted() && volNow > 0 &&
        (lastVolCueStep == 255 || std::abs(int(volNow) - int(lastVolCueStep)) >= 12) &&
        (nowMs - lastVolCueMs >= 170UL)) {
      lastVolCueStep = volNow;
      lastVolCueMs = nowMs;
      audio.play(aquarium::SoundEvent::SurfaceKiss, 0.0f);
    }
  } else if (action == Action::VolumeSlideEnd) {
    lastVolCueStep = 255;
    if (progressReady) {
      progressStore.putBool("muted", scene.isManualMuted());
      progressStore.putUChar("volume", scene.storedVolume());
    }
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium volume popup saved vol=%u muted=%d manual=%d\n",
                  scene.volume(), scene.isMuted(), scene.isManualMuted());
  } else if (action == Action::ToggleQuiet) {
    scene.toggleManualDayNight();
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    audio.setNightAmbience(scene.isQuiet());
  audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
    bool saved = false;
    if (progressReady) {
      saved = progressStore.putBool("quiet", scene.isQuiet()) == 1;
      progressStore.putUChar("day_bright", scene.dayBrightnessValue());
      progressStore.putUChar("night_bright", scene.nightBrightnessValue());
    }
    Serial.printf("aquarium quiet=%d curtain=%d muted=%d manual_mute=%d day_bright=%u night_bright=%u saved=%d\n",
                  scene.isQuiet(), scene.isCurtainActive(), scene.isMuted(), scene.isManualMuted(),
                  scene.dayBrightnessValue(), scene.nightBrightnessValue(), saved);
  } else if (action == Action::ToggleMute) {
    scene.toggleMute();
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    bool saved = false;
    if (progressReady) {
      saved = progressStore.putBool("muted", scene.isManualMuted()) == 1;
      progressStore.putUChar("volume", scene.storedVolume());
    }
    if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium muted=%d manual=%d vol=%u saved=%d\n",
                  scene.isMuted(), scene.isManualMuted(), scene.volume(), saved);
  } else if (action == Action::ToggleAmbient) {
    scene.cycleAmbientMode();
    if (guide.activePopup() == aquarium::FishGuide::Popup::Volume &&
        scene.ambientMode() != aquarium::AmbientMode::Off && scene.isMuted()) {
      scene.setMuted(false);
      if (progressReady) progressStore.putBool("muted", scene.isManualMuted());
    }
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    audio.setTheme(scene.theme());
    if (scene.ambientMode() == aquarium::AmbientMode::Jukebox && audioPackReadyFlag) {
      uint8_t startIdx = jukeTrackIdx;
      if (startIdx >= 3u && !audioStore.hasCustomBgmSlot(uint8_t(startIdx - 3u))) startIdx = 0u;
      loadJukeboxTrackNow(startIdx, true);
    }
    const bool saved = progressReady && progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode())) == 1;
    if (progressReady) progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
    Serial.printf("aquarium amb_mode=%u muted=%d saved=%d\n", static_cast<unsigned>(scene.ambientMode()), scene.isMuted(), saved);
  } else if (action == Action::NextJukeTrack) {
    jukeTrackIdx = audioStore.nextJukeboxTrackIndex(jukeTrackIdx);
    if (audioPackReadyFlag) {
      loadJukeboxTrackNow(jukeTrackIdx, true);
    } else {
      scene.showJukeboxTrackBanner(jukeTrackIdx, jukeTrackIdx >= 3u);
    }
    if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
  } else if (action == Action::CyclePureView) {
    scene.cyclePureView();
    if (progressReady) progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView()));
    Serial.printf("aquarium pure_view=%u\n", static_cast<unsigned>(scene.pureView()));
  } else if (action == Action::CycleClockStyle || action == Action::CycleClockStylePrev) {
    if (fadeFrame) {
      const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
      memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
      uiFadeStep = 1;
    }
    scene.cycleBigClockStyle(action == Action::CycleClockStylePrev ? -1 : 1);
    if (progressReady) progressStore.putUChar("clock_sty", static_cast<uint8_t>(scene.bigClockStyle()));
    if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::SurfaceKiss);
    Serial.printf("aquarium clock_style=%u\n", static_cast<unsigned>(scene.bigClockStyle()));
  } else if (action == Action::OpenAlbum) {
    albumIdx = 0;
    albumSlideLastMs = nowMs;
    audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium polaroid album opened count=%u\n", unsigned(polaroidGalleryCount));
  } else if (action == Action::AlbumPrev) {
    if (polaroidGalleryCount > 1) {
      albumIdx = uint8_t((albumIdx + polaroidGalleryCount - 1) % polaroidGalleryCount);
      albumSlideLastMs = nowMs;
      audio.play(aquarium::SoundEvent::TapWater);
    }
  } else if (action == Action::AlbumNext) {
    if (polaroidGalleryCount > 1) {
      albumIdx = uint8_t((albumIdx + 1) % polaroidGalleryCount);
      albumSlideLastMs = nowMs;
      audio.play(aquarium::SoundEvent::TapWater);
    }
  } else if (action == Action::AlbumToggleSlideshow) {
    if (polaroidGalleryCount == 0) guide.setAlbumSlideshow(false);
    albumSlideLastMs = nowMs;
    audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium album slideshow=%d\n", guide.albumSlideshow() ? 1 : 0);
  } else if (action == Action::AlbumDelete) {
    deletePolaroidSlot(albumIdx);
    audio.play(aquarium::SoundEvent::CrabShy);
  } else if (action == Action::AlbumClose) {
    audio.play(aquarium::SoundEvent::TapWater);
  } else if (action == Action::OpenDiagnostics) {
    audio.play(aquarium::SoundEvent::TapWater);
    Serial.println("aquarium hardware diagnostics opened");
  } else if (action == Action::InstantSnap) {
    scene.triggerInstantSnap();
    Serial.println("aquarium instant polaroid snap triggered");
  } else if (action == Action::TogglePureViewQuick) {
    scene.togglePureViewQuick();
    if (progressReady) progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView()));
    Serial.printf("aquarium pure_view quick=%u\n", static_cast<unsigned>(scene.pureView()));
  } else if (action == Action::ToggleGlassMist) {
    scene.setGlassMistEnabled(!scene.isGlassMistEnabled());
    if (progressReady) progressStore.putBool("glass_mist", scene.isGlassMistEnabled());
    Serial.printf("aquarium glass_mist=%d\n", scene.isGlassMistEnabled());
  } else if (action == Action::CycleHydrate) {
    scene.cycleHydrateMinutes();
    if (progressReady) progressStore.putUChar("hydrate_m", scene.hydrateMinutes());
    Serial.printf("aquarium hydrate_m=%u\n", scene.hydrateMinutes());
  } else if (action == Action::PeekHud) {
    scene.peekHud(6.0f);
    Serial.println("aquarium pure_view HUD peek 6s");
  } else if (action == Action::CycleBrightness) {
    lastManualBrightMs = nowMs;
    hasManualBright = true;
    scene.cycleBrightnessStep();
    bool saved = false;
    if (progressReady) {
      saved = progressStore.putUChar("day_bright", scene.dayBrightnessValue()) == 1
           && progressStore.putUChar("night_bright", scene.nightBrightnessValue()) == 1;
    }
    Serial.printf("aquarium bright day=%u night=%u saved=%d\n",
                  scene.dayBrightnessValue(), scene.nightBrightnessValue(), saved);
  } else if (action == Action::ToggleAutoDim) {
    scene.setAutoDim(!scene.isAutoDimEnabled());
    lastManualBrightMs = 0;
    hasManualBright = false;
    if (progressReady) progressStore.putBool("auto_dim", scene.isAutoDimEnabled());
    Serial.printf("aquarium auto_dim=%d\n", scene.isAutoDimEnabled());
  } else if (action == Action::CycleAlarm) {
    scene.cycleAlarmPreset();
    if (progressReady) {
      progressStore.putBool("alarm_on", scene.isAlarmEnabled());
      progressStore.putUShort("alarm_hm", static_cast<uint16_t>(scene.alarmMinutesOfDay()));
    }
    Serial.printf("aquarium alarm on=%d time=%02u:%02u\n",
                  scene.isAlarmEnabled(), unsigned(scene.alarmHourValue()), unsigned(scene.alarmMinuteValue()));
  } else if (action == Action::ToggleAutoDay) {
    scene.setAutoDayNight(!scene.isAutoDayNight());
    if (progressReady) progressStore.putBool("auto_day", scene.isAutoDayNight());
    Serial.printf("aquarium auto_day=%d curtain=%d\n", scene.isAutoDayNight(), scene.isCurtainActive());
  } else if (action == Action::ToggleBubbleClock) {
    scene.setShowBubbleClock(!scene.isBubbleClockShown());
    if (progressReady) progressStore.putBool("show_clock", scene.isBubbleClockShown());
    Serial.printf("aquarium show_clock=%d\n", scene.isBubbleClockShown());
  } else if (action == Action::ToggleHourlyChime) {
    scene.setHourlyChimeEnabled(!scene.isHourlyChimeEnabled());
    if (progressReady) progressStore.putBool("hr_chime", scene.isHourlyChimeEnabled());
    if (scene.isHourlyChimeEnabled() && !scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::ChimeBell);
    Serial.printf("aquarium hr_chime=%d\n", scene.isHourlyChimeEnabled());
  } else if (action == Action::CycleAutoSleep) {
    scene.cycleAutoSleep();
    if (progressReady) progressStore.putUChar("auto_sleep", scene.autoSleepMinutes());
    Serial.printf("aquarium auto_sleep=%u min\n", scene.autoSleepMinutes());
  } else if (action == Action::CycleTheme) {
    scene.cycleTheme();
    if (progressReady) {
      progressStore.putUChar("theme", static_cast<uint8_t>(scene.theme()));
      progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
    }
    Serial.printf("aquarium theme=%u preset=%u\n", static_cast<unsigned>(scene.theme()),
                  static_cast<unsigned>(scene.currentEcoPreset()));
  } else if (action == Action::CycleEcoPreset) {
    scene.cycleEcoPreset();
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    audio.setTheme(scene.theme());
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    if (progressReady) {
      progressStore.putUChar("theme", static_cast<uint8_t>(scene.theme()));
      progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode()));
      progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
    }
    Serial.printf("aquarium eco_preset=%u theme=%u amb=%u fish=%u\n",
                  static_cast<unsigned>(scene.currentEcoPreset()),
                  static_cast<unsigned>(scene.theme()),
                  static_cast<unsigned>(scene.ambientMode()),
                  scene.fishCount());
  } else if (action == Action::RandomizeTank) {
    scene.randomizeTank();
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    audio.setTheme(scene.theme());
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    if (progressReady) {
      progressStore.putUChar("theme", static_cast<uint8_t>(scene.theme()));
      progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode()));
      progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
    }
    Serial.printf("aquarium randomized theme=%u amb=%u fish=%u cave=%d clam=%.0f anem=%.0f\n",
                  static_cast<unsigned>(scene.theme()), static_cast<unsigned>(scene.ambientMode()),
                  scene.fishCount(), scene.cavePositionX(), scene.clamPositionX(), scene.anemonePositionX());
  } else if (action == Action::ResetDefaultLayout) {
    scene.resetDefaultLayout();
    Serial.println("aquarium default seabed layout restored");
  } else if (action == Action::ClearCacheConfirmed) {
    performSoftCacheReset();
  } else if (action == Action::SyncNetwork) {
    pendingNetSync = true;
    netSyncInteractive = true;
  } else if (action == Action::StartWifiPortal) {
    pendingWifiPortal = true;
  } else if (action == Action::StartPhoneStudio) {
    pendingPhoneStudio = true;
  } else if (action == Action::SleepScreen) {
    pendingTouchSleep = true;
  } else if (action == Action::TouchShutdown) {
    pendingTouchShutdown = true;
  } else if (action == Action::StartPomo15 || action == Action::StartPomo25 || action == Action::StartPomo45) {
    if (scene.shortTimerMode()) {
      const uint8_t mins = action == Action::StartPomo15 ? 3 : action == Action::StartPomo45 ? 10 : 5;
      scene.startShortTimer(mins);
      Serial.printf("aquarium short timer started=%u min\n", mins);
    } else {
      const uint8_t mins = action == Action::StartPomo15 ? 15 : action == Action::StartPomo45 ? 45 : 25;
      scene.startPomodoro(mins);
      Serial.printf("aquarium pomodoro started=%u min\n", mins);
    }
  } else if (action == Action::StopPomo) {
    if (scene.pomodoroActive() || scene.pomodoroInBreak()) {
      scene.stopPomodoro();
      Serial.println("aquarium timer stopped");
    } else {
      scene.toggleShortTimerMode();
      guide.openPopup(aquarium::FishGuide::Popup::Pomodoro);
      Serial.printf("aquarium timer_mode short=%d\n", scene.shortTimerMode());
    }
  } else if (action == Action::StartLaserToy) {
    if (scene.laserActive()) scene.stopLaserToy();
    else scene.startLaserToy();
    Serial.printf("aquarium laser_toy=%d\n", scene.laserActive());
  } else if (action == Action::StartBreathing) {
    if (scene.breathingActive()) scene.stopBreathingGuide();
    else scene.startBreathingGuide();
    Serial.printf("aquarium breathing_guide=%d\n", scene.breathingActive());
  } else if (action == Action::ReplayWonder) {
    const int8_t slot = guide.selectedWonderSlot();
    if (slot >= 0 && scene.replayWonder(uint8_t(slot))) {
      guide.clearSelectedWonder();
      guide.close();
      Serial.printf("aquarium wonder replayed slot=%d\n", int(slot));
    }
  } else if (action == Action::ClockHourDec || action == Action::ClockHourInc ||
             action == Action::ClockMinDec || action == Action::ClockMinInc) {
    if (editClockMin < 0) editClockMin = 12 * 60;
    int h = editClockMin / 60, m = editClockMin % 60;
    if (action == Action::ClockHourDec) h = (h + 23) % 24;
    else if (action == Action::ClockHourInc) h = (h + 1) % 24;
    else if (action == Action::ClockMinDec) m = (m + 59) % 60;
    else if (action == Action::ClockMinInc) m = (m + 1) % 60;
    editClockMin = h * 60 + m;
    audio.play(aquarium::SoundEvent::TapWater);
  } else if (action == Action::SaveClockTime) {
    if (editClockMin >= 0) {
      const uint8_t h = static_cast<uint8_t>(editClockMin / 60);
      const uint8_t m = static_cast<uint8_t>(editClockMin % 60);
      Wire.beginTransmission(0x51);
      Wire.write(0x00);
      Wire.write(0x00); // Control_1: running, 24h mode
      Wire.endTransmission();
      Wire.beginTransmission(0x51);
      Wire.write(0x04);
      Wire.write(0x00); // Seconds=0, clears OS flag
      Wire.write(aquarium::encodeBcd(m));
      Wire.write(aquarium::encodeBcd(h));
      const bool ok = Wire.endTransmission() == 0;
      rtcMinutes = editClockMin;
      savedLastClockMin = editClockMin;
      if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
      scene.applyClockMinutes(rtcMinutes, false);
      audio.play(aquarium::SoundEvent::FishHappy);
      Serial.printf("rtc saved %02u:%02u ok=%d\n", h, m, ok);
    }
  } else if (action == Action::SelectCharm) {
    const uint8_t slot = guide.chosenCharmSlot();
    const bool ok = (slot == 0) ? scene.equipCharm(0) : scene.toggleCharm(uint8_t(slot - 1u));
    if (ok) {
      Serial.printf("aquarium charms mask=0x%x eq=%u\n", scene.equippedCharms(), scene.equippedCharm);
    }
  } else if (action == Action::ToggleSceneryProp) {
    if (scene.toggleProp(guide.chosenSceneryProp())) {
      audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
      Serial.printf("aquarium scenery prop=%u mask=0x%02x\n", guide.chosenSceneryProp(), scene.propMask());
    }
  } else if (action == Action::RandomizeScenery) {
    scene.randomizeSceneryOnly(true);
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    Serial.printf("aquarium scenery randomized props=0x%02x charms=0x%x\n", scene.propMask(), scene.equippedCharms());
  } else if (action == Action::ToggleDailyScenery) {
    const bool en = scene.toggleDailySceneryRotate();
    Serial.printf("aquarium daily_scenery_rotate=%d\n", en ? 1 : 0);
  } else if (action == Action::ToggleAllScenery) {
    scene.toggleAllOrMinimalScenery();
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    Serial.printf("aquarium scenery bulk props=0x%02x charms=0x%x\n", scene.propMask(), scene.equippedCharms());
  } else if (action == Action::GuideInvite) {
    if (scene.toggleSpeciesInTank(guide.page())) {
      guide.triggerPreviewReact();
      Serial.printf("guide toggled species=%u in_tank=%d fish=%u\n",
                    guide.page() + 1, scene.isInTank(guide.page()), scene.fishCount());
    }
  } else if (action == Action::GuidePin) {
    if (scene.togglePinned(guide.page())) {
      if (progressReady) {
        progressStore.putUInt("pinned_mask", scene.pinnedMask());
        scene.pinnedDirty = false;
      }
      guide.triggerPreviewReact();
      Serial.printf("guide pin species=%u pinned=%d mask=0x%lx\n",
                    guide.page() + 1, scene.isPinned(guide.page()), (unsigned long)scene.pinnedMask());
    }
  } else if (action == Action::GuideCycleHat) {
    const unsigned sp = guide.page();
    if (sp < aquarium::TotalSpeciesCount && scene.affectionStars(sp) >= 3) {
      const uint8_t style = scene.cycleSpeciesHat(sp);
      if (progressReady) {
        progressStore.putBytes("hats", scene.allSpeciesHats(), aquarium::TotalSpeciesCount);
        scene.hatsDirty = false;
      }
      guide.triggerPreviewReact();
      Serial.printf("guide hat species=%u style=%u\n", sp + 1, unsigned(style));
    }
  } else if (action == Action::GuideNextInTank) {
    const unsigned nextSp = scene.nextInTankSpecies(guide.page());
    guide.setPage(nextSp);
    audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("guide jump to in-tank species=%u\n", nextSp + 1);
  } else if (action == Action::GuidePoke) {
    if (scene.isUnlocked(guide.page())) {
      scene.addAffection(guide.page(), 1);
      const uint8_t sp = guide.page();
      audio.play((sp == 6 || sp == 12 || sp == 13) ? aquarium::SoundEvent::PufferPuff : aquarium::SoundEvent::FishHappy);
      Serial.printf("guide poked species=%u\n", guide.page() + 1);
    }
  } else if (action != Action::None) {
    ++touchEvents;
    const auto point = (action == Action::Pinch || action == Action::PinchTick)
                     ? guide.touchPosition() : guide.feedingPoint();
    if (scene.isNightlightMode()) {
      scene.interact(point.x, point.y);
      Serial.printf("aquarium nightlight tap at %d,%d tone=%u\n", point.x, point.y, unsigned(scene.nightlightColorTone()));
    } else if (action == Action::Pinch && scene.clamAtTouch(point.x, point.y)) {
      scene.triggerMusicBubbles();
      Serial.println("aquarium clam music bubbles triggered!");
    } else if (action == Action::Single && (scene.wipeMist(point.x, point.y) || scene.interact(point.x, point.y))) {
      Serial.printf("aquarium interaction at %d,%d\n", point.x, point.y);
    } else if (action == Action::Pinch || action == Action::PinchTick) {
      const unsigned want = action == Action::Pinch ? 3u : 2u;
      const unsigned pellets = scene.scatterFood(point.x, point.y, want);
      Serial.printf("touch landscape=%d,%d feeding=%s pellets=%u\n", point.x, point.y,
                    action == Action::Pinch ? "pinch_start" : "pinch_tick", pellets);
    } else {
      const unsigned pellets = static_cast<unsigned>(scene.tapWater(point.x, point.y));
      Serial.printf("touch landscape=%d,%d feeding=tap pellets=%u photo=%d\n", point.x, point.y,
                    pellets, scene.photoRallyActive());
    }
  }
  if (wasOpen != guide.opened() || oldPage != guide.page()) {
    if (!wasOpen && guide.opened()) scene.clearUnreadDiscovery();
    Serial.printf("guide open=%d species=%u\n", guide.opened(), guide.page() + 1);
  }
  const bool uiTabChanged = (wasOpen != guide.opened()) || (wasSettings != guide.settingsOpened()) ||
                            (oldPage != guide.page()) || (oldScnTab != guide.sceneryTab()) ||
                            (oldSetTab != guide.settingsTab()) || (oldGrid != guide.guideGridOpened());
  if (uiTabChanged && action == Action::None && !scene.isMuted() && scene.volume() > 0) {
    // v28.0 Ultra-soft water-droplet tactile click when flipping Guide/Settings pages & tabs!
    audio.play(aquarium::SoundEvent::SurfaceKiss, 0.0f);
  }
  if (oldPage != guide.page() && progressReady) {
    const bool saved = progressStore.putUInt("guide_page", guide.page()) == sizeof(uint32_t);
    Serial.printf("guide page saved=%d page=%u\n", saved, guide.page() + 1);
  }
}

static bool loadProgress() {
  progressReady = progressStore.begin("aquarium", false);
  if (progressReady) {
    const uint8_t savedDay = progressStore.getUChar("day_bright", 50);
    const uint8_t savedNight = progressStore.getUChar("night_bright", aquarium::NightDefaultBrightness);
    scene.setModeBrightness(savedDay, savedNight);
    scene.setQuiet(progressStore.getBool("quiet", false), true);
    scene.restoreSavedVolume(progressStore.getUChar("volume", aquarium::DefaultVolume));
    scene.setMuted(progressStore.getBool("muted", false));
    if (scene.isQuiet() && !scene.isManualMuted()) scene.applyNightAutoMute();
    if (progressStore.isKey("amb_mode")) {
      scene.setAmbientMode(static_cast<aquarium::AmbientMode>(progressStore.getUChar("amb_mode", 1)));
    } else {
      scene.setAmbientSound(progressStore.getBool("ambient", true));
    }
    scene.setPureView(static_cast<aquarium::PureViewMode>(progressStore.getUChar("pure_view", 0)));
    scene.setBigClockStyle(static_cast<aquarium::BigClockStyle>(progressStore.getUChar("clock_sty", 0)));
    scene.setGlassMistEnabled(progressStore.getBool("glass_mist", true));
    scene.setHydrateMinutes(progressStore.getUChar("hydrate_m", 0));
    scene.setAutoDayNight(progressStore.getBool("auto_day", true));
    scene.setAutoDim(progressStore.getBool("auto_dim", true));
    {
      const bool alOn = progressStore.getBool("alarm_on", false);
      const uint16_t alHm = progressStore.getUShort("alarm_hm", 7 * 60 + 30);
      scene.setAlarm(alOn, uint8_t((alHm / 60) % 24), uint8_t(alHm % 60));
    }
    scene.setShowBubbleClock(progressStore.getBool("show_clock", true));
    scene.setAutoSleepMinutes(progressStore.getUChar("auto_sleep", 0));
    scene.setTheme(static_cast<aquarium::TankTheme>(progressStore.getUChar("theme", 0)));
    const uint8_t savedEco = progressStore.getUChar("eco_preset", 0);
    scene.setEcoPresetState(static_cast<aquarium::EcoPreset>(savedEco <= 4 ? savedEco : 0));
    const uint32_t savedFedDate = progressStore.getUInt("last_fed_d", 0);
    if (savedFedDate >= 20240101u) scene.setLastFedDate(savedFedDate);
    const uint32_t savedPearlDate = progressStore.getUInt("last_pearl_d", 0);
    if (savedPearlDate >= 20240101u) scene.setLastPearlDate(savedPearlDate);
    const uint32_t savedDigDate = progressStore.getUInt("dig_d", 0);
    const int16_t savedDigMin = progressStore.getShort("dig_m", -1);
    if (savedDigDate >= 20240101u && savedDigMin >= 0 && savedDigMin < 1440) {
      scene.setDigestStamp(savedDigDate, savedDigMin);
    }
    guide.setPage(progressStore.getUInt("guide_page", 0));
    const int8_t savedTemp = progressStore.getChar("temp_c", aquarium::Scene::InvalidTempC);
    const uint8_t savedWk = progressStore.getUChar("weather_k", 0);
    if (savedTemp != aquarium::Scene::InvalidTempC && savedTemp >= -60 && savedTemp <= 65 && savedWk <= 5) {
      scene.setLiveWeather(savedTemp, static_cast<aquarium::WeatherKind>(savedWk));
    }
    const int8_t savedTMin = progressStore.getChar("t_min_c", aquarium::Scene::InvalidTempC);
    const int8_t savedTMax = progressStore.getChar("t_max_c", aquarium::Scene::InvalidTempC);
    const int8_t savedRainP = progressStore.getChar("rain_p", -1);
    if (savedTMin != aquarium::Scene::InvalidTempC && savedTMax != aquarium::Scene::InvalidTempC) {
      scene.setDailyForecast(savedTMin, savedTMax, savedRainP);
    }
    scene.setHourlyChimeEnabled(progressStore.getBool("hr_chime", true));
    scene.totalFocusMinutes = progressStore.getUInt("f_tot_m", 0);
    scene.todayFocusCount = static_cast<uint16_t>(progressStore.getUShort("f_tod_c", 0));
    scene.todayFocusDate = progressStore.getUInt("f_tod_d", 0);
    scene.setNightlightColorTone(progressStore.getUChar("nl_tone", 0));
    jukeTrackIdx = uint8_t(progressStore.getUChar("juke_tr", 0) % 6u);
    savedJukeTrackIdx = jukeTrackIdx;
    if (progressStore.getBytesLength("focus_7d") == sizeof(aquarium::FocusWeekRecord)) {
      aquarium::FocusWeekRecord fwRec{};
      if (progressStore.getBytes("focus_7d", fwRec, sizeof(fwRec)) == sizeof(fwRec)) {
        aquarium::restoreFocusWeek(scene, fwRec);
      }
    }
    const int16_t savedClock = progressStore.getShort("last_min", -1);
    if (savedClock >= 0 && savedClock < 1440) savedLastClockMin = savedClock;
    const String savedSsid = progressStore.getString("wifi_ssid", "");
    const String savedPass = progressStore.getString("wifi_pass", "");
    strncpy(wifiSsid, savedSsid.c_str(), sizeof(wifiSsid) - 1);
    wifiSsid[sizeof(wifiSsid) - 1] = '\0';
    strncpy(wifiPass, savedPass.c_str(), sizeof(wifiPass) - 1);
    wifiPass[sizeof(wifiPass) - 1] = '\0';
    const String savedSsid2 = progressStore.getString("wifi_ssid2", "");
    const String savedPass2 = progressStore.getString("wifi_pass2", "");
    strncpy(wifiSsid2, savedSsid2.c_str(), sizeof(wifiSsid2) - 1);
    wifiSsid2[sizeof(wifiSsid2) - 1] = '\0';
    strncpy(wifiPass2, savedPass2.c_str(), sizeof(wifiPass2) - 1);
    wifiPass2[sizeof(wifiPass2) - 1] = '\0';
    const int16_t savedSyncMin = progressStore.getShort("sync_min", -1);
    scene.setNetworkInfo(wifiSsid, savedSyncMin);
    aquarium::StatsRecord statsRec{};
    if (progressStore.getBytesLength("stats") == sizeof(statsRec) &&
        progressStore.getBytes("stats", statsRec, sizeof(statsRec)) == sizeof(statsRec)) {
      aquarium::restoreStats(scene, statsRec);
      recordedMeals = scene.meals;
    }
    if (progressStore.getBytesLength("hats") == aquarium::TotalSpeciesCount) {
      uint8_t savedHats[aquarium::TotalSpeciesCount]{};
      if (progressStore.getBytes("hats", savedHats, sizeof(savedHats)) == sizeof(savedHats)) {
        scene.restoreSpeciesHats(savedHats, aquarium::TotalSpeciesCount);
      }
    }
    scene.restoreCrabHat(progressStore.getUChar("crab_hat", 0));
    for (int ni = 0; ni < aquarium::Scene::MaxBottleNotes; ++ni) {
      char key[10];
      snprintf(key, sizeof(key), "bnote%d", ni);
      if (progressStore.getBytesLength(key) == sizeof(aquarium::Scene::CustomBottleNote)) {
        aquarium::Scene::CustomBottleNote bn{};
        if (progressStore.getBytes(key, &bn, sizeof(bn)) == sizeof(bn) && bn.active) {
          scene.setCustomBottleNote(unsigned(ni), bn.width, bn.height,
                                    bn.width > 0 ? bn.bits : nullptr, bn.asciiFallback);
        }
      }
    }
    scene.bottleNotesDirty = false;
    for (int fi = 0; fi < aquarium::Scene::MaxCustomFishNames; ++fi) {
      char key[10];
      snprintf(key, sizeof(key), "fname%d", fi);
      if (progressStore.getBytesLength(key) == sizeof(aquarium::Scene::CustomFishName)) {
        aquarium::Scene::CustomFishName fn{};
        if (progressStore.getBytes(key, &fn, sizeof(fn)) == sizeof(fn) && fn.active) {
          scene.setFishNickname(fn.species, fn.width, fn.height,
                                fn.width > 0 ? fn.bits : nullptr, fn.asciiFallback);
        }
      }
    }
    scene.nicknamesDirty = false;
    scene.restoreMilestoneBadges(progressStore.getUChar("badges_m", 0),
                                 progressStore.getUShort("wishes_c", 0));
    aquarium::ScreenAxes stored;
    if (progressStore.getBytesLength("imu_axes") == sizeof(stored)) {
      progressStore.getBytes("imu_axes", &stored, sizeof(stored));
    }
    if (motion.setAxes(stored)) screenAxes = stored;
  }
  if (!progressReady) return false;
  const size_t colSize = progressStore.getBytesLength("collection");
  aquarium::CollectionRecord collection{};
  if (colSize == sizeof(collection) &&
      progressStore.getBytes("collection", collection, colSize) == colSize) {
    aquarium::restoreCollection(scene, collection);
  } else {
    aquarium::LegacyCollectionRecordV2 legacyV2{};
    aquarium::LegacyCollectionRecord legacyCol{};
    if (colSize == sizeof(legacyV2) &&
        progressStore.getBytes("collection", legacyV2, colSize) == colSize) {
      aquarium::restoreCollection(scene, legacyV2);
    } else if (colSize == sizeof(legacyCol) &&
               progressStore.getBytes("collection", legacyCol, colSize) == colSize) {
      aquarium::restoreCollection(scene, legacyCol);
    }
  }
  scene.setPinnedMask(progressStore.getUInt("pinned_mask", 0));
  scene.restoreDailyGoals(progressStore.getUInt("dg_date", 0), progressStore.getUChar("dg_mask", 0));
  const size_t wSize = progressStore.getBytesLength("wonders");
  aquarium::WonderRecord wonderRec{};
  if (wSize == sizeof(wonderRec) &&
      progressStore.getBytes("wonders", wonderRec, wSize) == wSize) {
    aquarium::restoreWonders(scene, wonderRec);
  } else {
    aquarium::LegacyWonderRecordV2 legacyV2{};
    aquarium::LegacyWonderRecord legacyW{};
    if (wSize == sizeof(legacyV2) &&
        progressStore.getBytes("wonders", legacyV2, wSize) == wSize) {
      aquarium::restoreWonders(scene, legacyV2);
    } else if (wSize == sizeof(legacyW) &&
               progressStore.getBytes("wonders", legacyW, wSize) == wSize) {
      aquarium::restoreWonders(scene, legacyW);
    }
  }
  aquarium::LayoutRecord layoutRec{};
  if (progressStore.getBytesLength("layout") == sizeof(layoutRec) &&
      progressStore.getBytes("layout", layoutRec, sizeof(layoutRec)) == sizeof(layoutRec)) {
    aquarium::restoreLayout(scene, layoutRec);
  }
  const int16_t savedChestX = progressStore.getShort("chest_x", -1);
  if (savedChestX >= 24 && savedChestX <= aquarium::W - 24) {
    scene.setChestPositionX(float(savedChestX));
  }
  const int16_t savedAirX = progressStore.getShort("air_x", -1);
  if (savedAirX >= 26 && savedAirX <= aquarium::W - 26) {
    scene.setAirStonePositionX(float(savedAirX));
  }
  scene.setAirStoneMode(progressStore.getUChar("air_m", 1));
  aquarium::EcoRecord ecoRec{};
  if (progressStore.getBytesLength("eco_v1") == sizeof(ecoRec) &&
      progressStore.getBytes("eco_v1", ecoRec, sizeof(ecoRec)) == sizeof(ecoRec)) {
    aquarium::restoreEco(scene, ecoRec);
  }
  aquarium::SceneryStateRecord scnRec{};
  if (progressStore.getBytesLength("scenery") == sizeof(scnRec) &&
      progressStore.getBytes("scenery", scnRec, sizeof(scnRec)) == sizeof(scnRec)) {
    aquarium::restoreSceneryState(scene, scnRec);
  }
  const size_t size = progressStore.getBytesLength("progress");
  aquarium::ProgressRecord record{};
  if (size == sizeof(record)) {
    return progressStore.getBytes("progress", record, size) == size
        && aquarium::restoreProgress(scene, record);
  }
  aquarium::LegacyProgressRecord legacy{};
  return size == sizeof(legacy) && progressStore.getBytes("progress", legacy, size) == size
      && aquarium::restoreProgress(scene, legacy);
}

static void saveProgressIfDue(uint32_t now, bool force = false) {
  if (!progressReady || (!progressDirty && !scene.collectionDirty && !scene.wonderDirty && !scene.statsDirty && !scene.layoutDirty && !scene.sceneryDirty && !scene.lastFedDirty && !scene.lastPearlDirty && !scene.digestStampDirty && !scene.pinnedDirty && !scene.dailyGoalsDirty && !scene.hatsDirty && !scene.bottleNotesDirty && !scene.nicknamesDirty && !scene.badgesDirty && !scene.ecoDirty && !scene.nightlightToneDirty && !scene.focusWeekDirty) || (!force && now - lastSaveMs < 10000)) return;
  lastSaveMs = now;
  if (progressDirty) {
    aquarium::ProgressRecord record;
    aquarium::encodeProgress(scene, record);
    if (progressStore.putBytes("progress", record, sizeof(record)) == sizeof(record)) {
      progressDirty = false;
      Serial.printf("aquarium progress saved meals=%lu\n", (unsigned long)scene.meals);
    } else {
      Serial.println("aquarium progress save failed");
    }
  }
  if (scene.collectionDirty) {
    aquarium::CollectionRecord collection;
    aquarium::encodeCollection(scene, collection);
    if (progressStore.putBytes("collection", collection, sizeof(collection)) == sizeof(collection)) {
      scene.collectionDirty = false;
      Serial.printf("aquarium collection saved unlocked=0x%x custom=%d\n",
                    scene.unlockedHidden, scene.customRoster);
    }
  }
  if (scene.wonderDirty) {
    aquarium::WonderRecord wrec;
    aquarium::encodeWonders(scene, wrec);
    if (progressStore.putBytes("wonders", wrec, sizeof(wrec)) == sizeof(wrec)) {
      scene.wonderDirty = false;
      Serial.printf("aquarium wonders saved charms=0x%x eq=%u\n", scene.unlockedCharms, scene.equippedCharm);
    }
  }
  if (scene.statsDirty) {
    aquarium::StatsRecord srec;
    aquarium::encodeStats(scene, srec);
    if (progressStore.putBytes("stats", srec, sizeof(srec)) == sizeof(srec)) {
      progressStore.putUInt("f_tot_m", scene.totalFocusMinutes);
      progressStore.putUShort("f_tod_c", scene.todayFocusCount);
      progressStore.putUInt("f_tod_d", scene.todayFocusDate);
      scene.statsDirty = false;
      Serial.printf("aquarium stats saved days=%u meals=%lu focus=%lu clean=%lu\n",
                    unsigned(scene.companionDays), (unsigned long)scene.meals,
                    (unsigned long)scene.focusSessions, (unsigned long)scene.mistCleans);
    }
  }
  if (scene.lastFedDirty && scene.lastFedDate() >= 20240101u) {
    progressStore.putUInt("last_fed_d", scene.lastFedDate());
    scene.lastFedDirty = false;
  }
  if (scene.lastPearlDirty && scene.lastPearlDate() >= 20240101u) {
    progressStore.putUInt("last_pearl_d", scene.lastPearlDate());
    scene.lastPearlDirty = false;
  }
  if (scene.digestStampDirty && scene.digestDate() >= 20240101u && scene.digestMinutes() >= 0) {
    progressStore.putUInt("dig_d", scene.digestDate());
    progressStore.putShort("dig_m", scene.digestMinutes());
    scene.digestStampDirty = false;
  }
  if (scene.layoutDirty) {
    aquarium::LayoutRecord lrec;
    aquarium::encodeLayout(scene, lrec);
    if (progressStore.putBytes("layout", lrec, sizeof(lrec)) == sizeof(lrec)) {
      progressStore.putShort("chest_x", static_cast<int16_t>(scene.chestPositionX() + 0.5f));
      progressStore.putShort("air_x", static_cast<int16_t>(scene.airStonePositionX() + 0.5f));
      progressStore.putUChar("air_m", scene.airStoneLevel());
      scene.layoutDirty = false;
      Serial.printf("aquarium layout saved cave=%d clam=%.0f anem=%.0f chest=%.0f air=%.0f\n",
                    scene.cavePositionX(), scene.clamPositionX(), scene.anemonePositionX(),
                    scene.chestPositionX(), scene.airStonePositionX());
    }
  }
  if (scene.pinnedDirty) {
    progressStore.putUInt("pinned_mask", scene.pinnedMask());
    scene.pinnedDirty = false;
  }
  if (scene.dailyGoalsDirty) {
    progressStore.putUInt("dg_date", scene.dailyGoalDate());
    progressStore.putUChar("dg_mask", scene.dailyGoalMask());
    scene.dailyGoalsDirty = false;
  }
  if (scene.hatsDirty) {
    progressStore.putBytes("hats", scene.allSpeciesHats(), aquarium::TotalSpeciesCount);
    progressStore.putUChar("crab_hat", scene.crabHat());
    scene.hatsDirty = false;
  }
  if (scene.bottleNotesDirty) {
    for (int ni = 0; ni < aquarium::Scene::MaxBottleNotes; ++ni) {
      char key[10];
      snprintf(key, sizeof(key), "bnote%d", ni);
      const auto *bn = scene.customBottleNote(unsigned(ni));
      if (bn && bn->active) progressStore.putBytes(key, bn, sizeof(*bn));
      else progressStore.remove(key);
    }
    scene.bottleNotesDirty = false;
  }
  if (scene.nicknamesDirty) {
    for (int fi = 0; fi < aquarium::Scene::MaxCustomFishNames; ++fi) {
      char key[10];
      snprintf(key, sizeof(key), "fname%d", fi);
      const auto *fn = scene.fishNicknameSlot(unsigned(fi));
      if (fn && fn->active) progressStore.putBytes(key, fn, sizeof(*fn));
      else progressStore.remove(key);
    }
    scene.nicknamesDirty = false;
  }
  if (scene.badgesDirty) {
    progressStore.putUChar("badges_m", scene.milestoneBadgesMask());
    progressStore.putUShort("wishes_c", scene.starWishCount());
    scene.badgesDirty = false;
  }
  if (scene.ecoDirty) {
    aquarium::EcoRecord erec{};
    aquarium::encodeEco(scene, erec);
    if (progressStore.putBytes("eco_v1", erec, sizeof(erec)) == sizeof(erec)) {
      scene.ecoDirty = false;
    }
  }
  if (scene.nightlightToneDirty) {
    progressStore.putUChar("nl_tone", scene.nightlightColorTone());
    scene.nightlightToneDirty = false;
  }
  if (scene.focusWeekDirty) {
    aquarium::FocusWeekRecord fwRec{};
    aquarium::encodeFocusWeek(scene, fwRec);
    if (progressStore.putBytes("focus_7d", fwRec, sizeof(fwRec)) == sizeof(fwRec)) {
      scene.focusWeekDirty = false;
    }
  }
  if (scene.sceneryDirty) {
    aquarium::SceneryStateRecord scnRec{};
    aquarium::encodeSceneryState(scene, scnRec);
    if (progressStore.putBytes("scenery", scnRec, sizeof(scnRec)) == sizeof(scnRec)) {
      scene.sceneryDirty = false;
    }
  }
}

static bool writeRtcDateTime(uint16_t year, uint8_t month, uint8_t day,
                             uint8_t hour, uint8_t minute, uint8_t second = 0) {
  Wire.beginTransmission(0x51);
  Wire.write(0x00);
  Wire.write(0x00); // Control_1: running, 24h mode
  Wire.endTransmission();
  Wire.beginTransmission(0x51);
  Wire.write(0x04);
  Wire.write(aquarium::encodeBcd(second) & 0x7f); // clears OS flag
  Wire.write(aquarium::encodeBcd(minute));
  Wire.write(aquarium::encodeBcd(hour));
  if (year >= 2024 && year <= 2099 && month >= 1 && month <= 12 && day >= 1 && day <= 31) {
    Wire.write(aquarium::encodeBcd(day));
    Wire.write(0x00); // Weekday (unused)
    Wire.write(aquarium::encodeBcd(month));
    Wire.write(aquarium::encodeBcd(static_cast<uint8_t>(year - 2000)));
  }
  return Wire.endTransmission() == 0;
}

static void applyNetworkSyncResult(const aquarium::NetSyncResult &res, bool interactive) {
  if (res.hasTime) {
    const bool ok = writeRtcDateTime(res.year, res.month, res.day, res.hour, res.minute, res.second);
    rtcDate = {res.year, res.month, res.day};
    rtcMinutes = int(res.hour) * 60 + int(res.minute);
    savedLastClockMin = rtcMinutes;
    if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
    scene.applyCalendarDate(rtcDate);
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    scene.applyClockMinutes(rtcMinutes, false);
    Serial.printf("aquarium ntp synced %04u-%02u-%02u %02u:%02u:%02u ok=%d days=%u\n",
                  unsigned(res.year), unsigned(res.month), unsigned(res.day),
                  unsigned(res.hour), unsigned(res.minute), unsigned(res.second),
                  ok, unsigned(scene.companionDays));
  }
  if (res.hasWeather) {
    scene.setLiveWeather(res.tempC, res.weather);
    if (progressReady) {
      progressStore.putChar("temp_c", res.tempC);
      progressStore.putUChar("weather_k", static_cast<uint8_t>(res.weather));
    }
    Serial.printf("aquarium weather synced temp=%dC kind=%u\n",
                  int(res.tempC), static_cast<unsigned>(res.weather));
  }
  if (res.hasDaily) {
    scene.setDailyForecast(res.tempMinC, res.tempMaxC, res.rainProbPct);
    if (progressReady) {
      progressStore.putChar("t_min_c", res.tempMinC);
      progressStore.putChar("t_max_c", res.tempMaxC);
      progressStore.putChar("rain_p", res.rainProbPct);
    }
    Serial.printf("aquarium daily forecast synced min=%dC max=%dC rain=%d%%\n",
                  int(res.tempMinC), int(res.tempMaxC), int(res.rainProbPct));
  }
  if (res.hasTime || res.hasWeather) {
    const int syncedAt = rtcMinutes >= 0 ? rtcMinutes : scene.currentClockMinutes();
    scene.setNetworkInfo(wifiSsid, syncedAt);
    if (progressReady && syncedAt >= 0) progressStore.putShort("sync_min", static_cast<int16_t>(syncedAt));
    scene.showSyncBanner(aquarium::SyncBanner::SyncOk);
    if (interactive) audio.play(aquarium::SoundEvent::FishHappy);
  } else if (interactive) {
    scene.showSyncBanner(aquarium::SyncBanner::SyncFail);
    audio.play(aquarium::SoundEvent::CrabShy);
    Serial.printf("aquarium net sync failed connected=%d\n", res.connected ? 1 : 0);
  } else {
    Serial.printf("aquarium auto net sync skipped/offline connected=%d\n", res.connected ? 1 : 0);
  }
}

static void bgNetSyncTask(void *) {
  bool usedBak = false;
  const auto res = aquarium::syncNtpAndWeatherDual(bgNetSsid, bgNetPass, bgNetSsid2, bgNetPass2,
                                                   nullptr, bgNetTimeoutMs, &bgNetSyncCancel, &usedBak);
  bgNetSyncResult = res;
  bgNetMinStack = uxTaskGetStackHighWaterMark(nullptr);
  bgNetSyncDone = true;
  bgNetSyncRunning = false;
  vTaskDelete(nullptr);
}

static bool startBackgroundNetSync(uint32_t timeoutMs = 7000) {
  if (bgNetSyncRunning || (!wifiSsid[0] && !wifiSsid2[0])) return false;
  restoreActiveCpuClock();
  releaseHotSramCaches();
  strncpy(bgNetSsid, wifiSsid, sizeof(bgNetSsid) - 1);
  bgNetSsid[sizeof(bgNetSsid) - 1] = '\0';
  strncpy(bgNetPass, wifiPass, sizeof(bgNetPass) - 1);
  bgNetPass[sizeof(bgNetPass) - 1] = '\0';
  strncpy(bgNetSsid2, wifiSsid2, sizeof(bgNetSsid2) - 1);
  bgNetSsid2[sizeof(bgNetSsid2) - 1] = '\0';
  strncpy(bgNetPass2, wifiPass2, sizeof(bgNetPass2) - 1);
  bgNetPass2[sizeof(bgNetPass2) - 1] = '\0';
  bgNetTimeoutMs = timeoutMs;
  bgNetSyncCancel = false;
  bgNetSyncDone = false;
  bgNetSyncRunning = true;
  lastNetSyncMs = millis();
  if (xTaskCreatePinnedToCore(bgNetSyncTask, "aq_netsync", 6144, nullptr, 1, nullptr, 0) != pdPASS) {
    bgNetSyncRunning = false;
    allocHotSramCaches();
    Serial.println("aquarium bg net sync: task create failed");
    return false;
  }
  Serial.printf("aquarium bg net sync started ssid=%s heap=%u blk=%u\n",
                bgNetSsid, ESP.getFreeHeap(),
                unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
  return true;
}

static void cancelAndWaitBgNetSync(uint32_t maxWaitMs, void (*tickCb)() = nullptr) {
  if (!bgNetSyncRunning) return;
  bgNetSyncCancel = true;
  const uint32_t t0 = millis();
  while (bgNetSyncRunning && millis() - t0 < maxWaitMs) {
    if (tickCb) tickCb();
    delay(20);
  }
  if (!bgNetSyncRunning) bgNetSyncDone = false;
}

static void pollBackgroundNetSync() {
  if (!bgNetSyncDone) return;
  bgNetSyncDone = false;
  const auto res = bgNetSyncResult;
  Serial.printf("aquarium bg net sync finished connected=%d time=%d weather=%d stack_hwm=%u heap=%u\n",
                res.connected ? 1 : 0, res.hasTime ? 1 : 0, res.hasWeather ? 1 : 0,
                unsigned(bgNetMinStack), ESP.getFreeHeap());
  applyNetworkSyncResult(res, false);
  allocHotSramCaches();
}

static void performNetworkSync() {
  const bool interactive = netSyncInteractive;
  pendingNetSync = false;
  netSyncInteractive = true;
  lastNetSyncMs = millis();
  if (!wifiSsid[0] && !wifiSsid2[0]) {
    if (interactive) {
      guide.close();
      scene.showSyncBanner(aquarium::SyncBanner::NeedWifi);
      audio.play(aquarium::SoundEvent::TapWater);
      Serial.println("aquarium net sync: no Wi-Fi configured (tap 手机配网 or send W<SSID>|<PASS>)");
    }
    return;
  }
  restoreActiveCpuClock();
  Serial.printf("aquarium net sync starting ssid=%s bak=%s interactive=%d\n",
                wifiSsid, wifiSsid2[0] ? wifiSsid2 : "-", interactive ? 1 : 0);
  waitLcdIdle();
  audio.stop();
  releaseHotSramCaches();
  static uint32_t lastOverlayMs = 0;
  static float overlayTime = 0.0f;
  overlayTime = scene.time;
  lastOverlayMs = 0;
  const auto tickUi = []() {
    feedWdt();
    const uint32_t now = millis();
    if (frame && (lastOverlayMs == 0 || now - lastOverlayMs >= 60)) {
      lastOverlayMs = now;
      overlayTime += 0.06f;
      aquarium::drawSyncingOverlay(frame, overlayTime);
      LCD_DrawLandscape(frame);
    }
  };
  if (interactive) tickUi();
  void (*uiCb)() = static_cast<void (*)()>(tickUi);
  aquarium::NetSyncResult res{};
  if (bgNetSyncRunning && !bgNetSyncCancel &&
      strcmp(bgNetSsid, wifiSsid) == 0 && strcmp(bgNetPass, wifiPass) == 0) {
    // Reuse the in-flight background sync cleanly instead of spawning a second Wi-Fi session.
    while (bgNetSyncRunning) {
      if (uiCb) uiCb();
      delay(20);
    }
    bgNetSyncDone = false;
    res = bgNetSyncResult;
  } else {
    cancelAndWaitBgNetSync(5000, uiCb);
    res = aquarium::syncNtpAndWeatherDual(wifiSsid, wifiPass, wifiSsid2, wifiPass2, uiCb, interactive ? 10000 : 7500);
  }
  audio.resume(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  if (interactive) guide.close();
  applyNetworkSyncResult(res, interactive);
  allocHotSramCaches();
  lastFrameUs = micros();
}

static void performWifiPortal() {
  pendingWifiPortal = false;
  restoreActiveCpuClock();
  Serial.println("aquarium starting SoftAP Wi-Fi portal: Aquarium-WiFi (192.168.4.1)");
  waitLcdIdle();
  audio.stop();
  releaseHotSramCaches();
  guide.close();
  static uint32_t portalStartMs = 0;
  static uint32_t lastPortalDrawMs = 0;
  static float portalAnim = 0.0f;
  portalStartMs = millis();
  lastPortalDrawMs = 0;
  portalAnim = scene.time;
  const auto tickPortal = []() {
    feedWdt();
    const uint32_t now = millis();
    if (frame && (lastPortalDrawMs == 0 || now - lastPortalDrawMs >= 80)) {
      lastPortalDrawMs = now;
      portalAnim += 0.08f;
      aquarium::drawWifiPortalOverlay(frame, portalAnim);
      LCD_DrawLandscape(frame);
    }
  };
  const auto checkCancel = []() -> bool {
    if (!touchReady || millis() - portalStartMs < 750) return false;
    if (!Touch2_Read_Data()) return false;
    uint16_t rx = 0, ry = 0;
    uint8_t pts = 0;
    return Touch2_Get_XY(&rx, &ry, nullptr, &pts, 1) && pts > 0;
  };
  tickPortal();
  cancelAndWaitBgNetSync(5000, tickPortal);
  char newSsid[40]{};
  char newPass[68]{};
  strncpy(newSsid, wifiSsid, sizeof(newSsid) - 1);
  const bool saved = aquarium::runWifiConfigPortal(newSsid, sizeof(newSsid), newPass, sizeof(newPass),
                                                   tickPortal, checkCancel, 180000, wifiSsid2);
  audio.resume(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  if (saved && newSsid[0]) {
    aquarium::rotateDualWifiCredentials(wifiSsid, sizeof(wifiSsid), wifiPass, sizeof(wifiPass),
                                        wifiSsid2, wifiPass2, newSsid, newPass);
    if (progressReady) {
      progressStore.putString("wifi_ssid", wifiSsid);
      progressStore.putString("wifi_pass", wifiPass);
      progressStore.putString("wifi_ssid2", wifiSsid2);
      progressStore.putString("wifi_pass2", wifiPass2);
    }
    scene.setNetworkInfo(wifiSsid, -1);
    Serial.printf("aquarium portal saved wifi ssid=%s bak=%s (pass len=%u)\n",
                  wifiSsid, wifiSsid2[0] ? wifiSsid2 : "-", unsigned(strlen(wifiPass)));
    pendingNetSync = true;
    netSyncInteractive = true;
  } else {
    Serial.println("aquarium Wi-Fi portal closed without saving");
  }
  allocHotSramCaches();
  lastActivityMs = millis();
  lastFrameUs = micros();
}

static void saveBottleNotesNow() {
  if (!progressReady) return;
  for (int ni = 0; ni < aquarium::Scene::MaxBottleNotes; ++ni) {
    char key[10];
    snprintf(key, sizeof(key), "bnote%d", ni);
    const auto *bn = scene.customBottleNote(unsigned(ni));
    if (bn && bn->active) progressStore.putBytes(key, bn, sizeof(*bn));
    else progressStore.remove(key);
  }
  scene.bottleNotesDirty = false;
}

static void saveFishNicknamesNow() {
  if (!progressReady) return;
  for (int fi = 0; fi < aquarium::Scene::MaxCustomFishNames; ++fi) {
    char key[10];
    snprintf(key, sizeof(key), "fname%d", fi);
    const auto *fn = scene.fishNicknameSlot(unsigned(fi));
    if (fn && fn->active) progressStore.putBytes(key, fn, sizeof(*fn));
    else progressStore.remove(key);
  }
  scene.nicknamesDirty = false;
}

static void flushAllStateNow();

static void performPhoneStudio() {
  pendingPhoneStudio = false;
  restoreActiveCpuClock();
  Serial.println("aquarium starting on-demand Phone Wireless Studio 6.0");
  while (audioBakerRunning) { feedWdt(); delay(10); }
  waitLcdIdle();
  audio.stop();
  releaseHotSramCaches();
  guide.close();
  struct StudioScratch {
    uint8_t bmpRow[aquarium::W * 3];
    uint8_t noteBits[aquarium::Scene::BottleNoteBytes];
    uint8_t nameBits[aquarium::Scene::FishNameBytes];
    char backupBuf[1024];
  };
  auto *scratch = static_cast<StudioScratch *>(heap_caps_malloc(sizeof(StudioScratch), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!scratch) scratch = static_cast<StudioScratch *>(heap_caps_malloc(sizeof(StudioScratch), MALLOC_CAP_8BIT));
  if (!scratch) {
    Serial.println("aquarium Phone Studio: scratch alloc failed");
    allocHotSramCaches();
    audio.resume(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    return;
  }
  // Ensure we always have at least 1 gorgeous snapshot in the 6-photo Polaroid gallery!
  if (polaroidGalleryCount == 0 && frame) {
    scene.draw(frame, false);
    savePolaroidSnapshot(frame, false);
  }
  cancelAndWaitBgNetSync(4000);

  // Connect to saved Primary (or Backup) Wi-Fi so phone stays on LAN, else fall back to zero-config AP!
  char urlBuf[40] = "192.168.4.1";
  char hintBuf[48] = "WIFI: AQUARIUM-28  PW: 12345678";
  bool usingAp = true;
  auto tryStudioSta = [&](const char *ssid, const char *pass, uint32_t waitMs) -> bool {
    if (!ssid || !ssid[0]) return false;
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(ssid, pass);
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < waitMs) {
      feedWdt();
      if (frame) {
        aquarium::drawPhoneStudioOverlay(frame, scene.time + (millis() - t0) * 0.001f, "CONNECTING...", "LAN WIFI");
        LCD_DrawLandscape(frame);
      }
      delay(60);
    }
    return WiFi.status() == WL_CONNECTED;
  };
  if (tryStudioSta(wifiSsid, wifiPass, 4200) ||
      (wifiSsid2[0] && strcmp(wifiSsid2, wifiSsid) != 0 && tryStudioSta(wifiSsid2, wifiPass2, 3600))) {
    usingAp = false;
    const String ip = WiFi.localIP().toString();
    snprintf(urlBuf, sizeof(urlBuf), "%s", ip.c_str());
    snprintf(hintBuf, sizeof(hintBuf), "HTTP://%s", ip.c_str());
  } else {
    WiFi.disconnect(true, false);
  }
  if (usingAp) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("Aquarium-28", "12345678");
    const String ip = WiFi.softAPIP().toString();
    snprintf(urlBuf, sizeof(urlBuf), "%s", ip.c_str());
    snprintf(hintBuf, sizeof(hintBuf), "WIFI: AQUARIUM-28  PW:12345678");
  }

  WebServer server(80);
  bool wroteNewNote = false;
  bool syncedPhoneClock = false;
  bool restoredBackup = false;
  String remoteCmd;
  int remoteId = 0;
  uint32_t autoExitAtMs = 0;
  server.on("/", HTTP_GET, [&]() {
    server.send_P(200, "text/html; charset=utf-8", aquarium::kPhoneStudioHtml);
  });
  server.on("/status", HTTP_GET, [&]() {
    const auto pwr = power.status();
    uint32_t weekFocus = 0;
    for (int d = 0; d < 7; ++d) weekFocus += scene.focusWeekDayMinutes(d);
    char js[1240];
    int pos = snprintf(js, sizeof(js),
             "{\"fw\":\"V33.1\",\"cpu\":%lu,\"eco\":%d,\"bright\":%u,\"vol\":%u,\"muted\":%d,\"amb\":%u,\"hasAlarm\":%d,\"hasGreet\":%d,"
             "\"notes\":%u,\"names\":%u,\"gallery\":%u,\"alarm\":\"%02u:%02u\",\"alarmOn\":%d,"
             "\"vbat\":%.2f,\"batPct\":%d,\"usb\":%d,\"temp\":%d,\"tMin\":%d,\"tMax\":%d,\"fps\":%.1f,\"days\":%u,\"meals\":%lu,"
             "\"fsUsed\":%lu,\"fsTot\":%lu,\"hatched\":%u,\"blooms\":%u,\"bgmMask\":%u,\"favSp\":%u,\"weekFocus\":%lu,"
             "\"pm\":%u,\"cm\":%u,\"cu\":%u,\"ar\":%d,\"roster\":[",
             static_cast<unsigned long>(currentCpuMhz), pwr.ecoMode ? 1 : 0,
             unsigned(scene.brightness()), unsigned(scene.volume()), scene.isMuted() ? 1 : 0,
             unsigned(scene.ambientMode()), audioStore.hasCustomAlarm() ? 1 : 0, audioStore.hasCustomGreet() ? 1 : 0,
             scene.customBottleNoteCount(), scene.customFishNameCount(),
             unsigned(polaroidGalleryCount), unsigned(scene.alarmHourValue()),
             unsigned(scene.alarmMinuteValue()), scene.isAlarmEnabled() ? 1 : 0,
             double(pwr.voltage), int(pwr.percent), pwr.usbPowered ? 1 : 0,
             int(scene.realTemperatureC()), int(scene.dailyTempMinC()), int(scene.dailyTempMaxC()), double(diagFps),
             unsigned(scene.companionDays), (unsigned long)scene.meals,
             (unsigned long)audioStore.usedKb(), (unsigned long)audioStore.totalKb(),
             unsigned(scene.hatchedFryCount()), unsigned(scene.totalBloomsCount()),
             unsigned(audioStore.customBgmMask()), unsigned(scene.favoriteSpecies()),
             (unsigned long)weekFocus, unsigned(scene.propMask()), unsigned(scene.equippedCharms()),
             unsigned(scene.unlockedCharms), scene.dailySceneryRotateEnabled() ? 1 : 0);
    if (pos < 0) pos = 0;
    for (unsigned i = 0; i < scene.fishCount() && pos < int(sizeof(js)) - 64; ++i) {
      const uint8_t sp = scene.fish[i].species;
      const int n = snprintf(js + pos, sizeof(js) - size_t(pos),
               "%s{\"sp\":%u,\"aff\":%u,\"st\":%u,\"pin\":%d,\"hat\":%u}",
               i > 0 ? "," : "", unsigned(sp),
               unsigned(sp < aquarium::TotalSpeciesCount ? scene.affection[sp] : 0),
               unsigned(scene.affectionStars(sp)), scene.isPinned(sp) ? 1 : 0,
               unsigned(scene.speciesHat(sp)));
      if (n > 0) pos += n;
    }
    if (pos < int(sizeof(js)) - 3) {
      js[pos++] = ']'; js[pos++] = '}'; js[pos] = '\0';
    }
    server.send(200, "application/json", js);
  });
  // v15.0 Phone Studio 5.0 Streaming FFat Audio Upload (zero big RAM buffer: streams straight into FFat /audio/*.adp!)
  File auUploadFile;
  bool auUploadOk = false;
  size_t auUploadBytes = 0;
  size_t auUploadLimit = aquarium::AudioFlashStore::MaxTrackBytes;
  String auUploadPath;
  server.on("/audio_upload", HTTP_POST,
    [&]() {
      if (auUploadFile) auUploadFile.close();
      if (auUploadOk && auUploadBytes >= sizeof(aquarium::AdpHeader) + 64u) {
        audioStore.refreshFlags();
        jukeLoaded = false; // Reload fresh track when returning to tank!
        jukeAlarmLoaded = false;
        server.send(200, "text/plain", "OK");
        Serial.printf("aquarium phone uploaded custom audio %s (%u B)\n", auUploadPath.c_str(), unsigned(auUploadBytes));
      } else {
        if (auUploadPath.length() > 0 && FFat.exists(auUploadPath)) FFat.remove(auUploadPath);
        server.send(400, "text/plain", "bad audio");
      }
    },
    [&]() {
      HTTPUpload &up = server.upload();
      if (up.status == UPLOAD_FILE_START) {
        const String slot = server.arg("slot");
        auUploadOk = false;
        auUploadBytes = 0;
        if (slot == "alarm") {
          auUploadPath = aquarium::AudioFlashStore::CustomAlarmPath;
          auUploadLimit = aquarium::AudioFlashStore::MaxTrackBytes;
        } else if (slot == "greet") {
          auUploadPath = aquarium::AudioFlashStore::CustomGreetPath;
          auUploadLimit = aquarium::AudioFlashStore::MaxSfxBytes;
        } else if (slot == "bgm2") {
          auUploadPath = aquarium::AudioFlashStore::CustomBgmPath2;
          auUploadLimit = aquarium::AudioFlashStore::MaxTrackBytes;
        } else if (slot == "bgm3") {
          auUploadPath = aquarium::AudioFlashStore::CustomBgmPath3;
          auUploadLimit = aquarium::AudioFlashStore::MaxTrackBytes;
        } else {
          auUploadPath = aquarium::AudioFlashStore::CustomBgmPath;
          auUploadLimit = aquarium::AudioFlashStore::MaxTrackBytes;
        }
        if (audioStore.isReady() && !audioBakerRunning) {
          auUploadFile = FFat.open(auUploadPath, FILE_WRITE);
          auUploadOk = bool(auUploadFile);
        }
      } else if (up.status == UPLOAD_FILE_WRITE) {
        if (auUploadOk && auUploadFile) {
          if (auUploadBytes == 0 && up.currentSize >= 4) {
            uint32_t magic = 0;
            memcpy(&magic, up.buf, 4);
            if (magic != aquarium::AdpMagic) auUploadOk = false;
          }
          if (auUploadOk && auUploadBytes + up.currentSize <= auUploadLimit) {
            if (auUploadFile.write(up.buf, up.currentSize) != up.currentSize) auUploadOk = false;
            else auUploadBytes += up.currentSize;
          } else {
            auUploadOk = false;
          }
        }
      } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
        if (auUploadFile) auUploadFile.close();
        if (up.status == UPLOAD_FILE_ABORTED) auUploadOk = false;
      }
    });
  server.on("/audio_clear", HTTP_POST, [&]() {
    const String slot = server.arg("slot");
    const char *p = slot == "alarm" ? aquarium::AudioFlashStore::CustomAlarmPath
                  : slot == "greet" ? aquarium::AudioFlashStore::CustomGreetPath
                  : slot == "bgm2"  ? aquarium::AudioFlashStore::CustomBgmPath2
                  : slot == "bgm3"  ? aquarium::AudioFlashStore::CustomBgmPath3
                  : aquarium::AudioFlashStore::CustomBgmPath;
    audioStore.removeCustom(p);
    if ((slot == "bgm" && jukeTrackIdx == 3u) ||
        (slot == "bgm2" && jukeTrackIdx == 4u) ||
        (slot == "bgm3" && jukeTrackIdx == 5u)) {
      jukeTrackIdx = 0u;
      if (progressReady) progressStore.putUChar("juke_tr", 0u);
    }
    jukeLoaded = false;
    jukeAlarmLoaded = false;
    server.send(200, "text/plain", "CLEARED");
  });
  server.on("/controls", HTTP_POST, [&]() {
    if (server.hasArg("bright")) {
      const int b = std::max(6, std::min(100, int(server.arg("bright").toInt())));
      if (scene.isQuiet()) scene.setModeBrightness(scene.dayBrightnessValue(), uint8_t(b));
      else scene.setModeBrightness(uint8_t(b), scene.nightBrightnessValue());
      lastManualBrightMs = millis();
      hasManualBright = true;
      smoothBrightness = float(scene.brightness());
      appliedBrightness = scene.brightness();
      appliedDuty10 = aquarium::perceptualBacklightDuty10Bit(smoothBrightness);
      Set_Backlight_Fine(smoothBrightness);
      if (progressReady) {
        progressStore.putUChar("day_bright", scene.dayBrightnessValue());
        progressStore.putUChar("night_bright", scene.nightBrightnessValue());
      }
    }
    if (server.hasArg("muted")) {
      scene.setMuted(server.arg("muted").toInt() != 0);
      if (progressReady) progressStore.putBool("muted", scene.isManualMuted());
    }
    if (server.hasArg("vol")) {
      const int v = std::max(0, std::min(100, int(server.arg("vol").toInt())));
      scene.setVolume(uint8_t(v));
      if (progressReady) {
        progressStore.putBool("muted", scene.isManualMuted());
        progressStore.putUChar("volume", scene.storedVolume());
      }
      if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::SurfaceKiss, 0.0f);
    }
    if (server.hasArg("amb")) {
      const int a = server.arg("amb").toInt();
      if (a >= 0 && a <= 5) {
        scene.setAmbientMode(static_cast<aquarium::AmbientMode>(a));
        if (progressReady) progressStore.putUChar("amb_mode", uint8_t(a));
      }
    }
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    server.send(200, "text/plain", "OK");
    Serial.printf("aquarium phone controls bright=%u vol=%u muted=%d amb=%u\n",
                  unsigned(scene.brightness()), unsigned(scene.volume()),
                  scene.isMuted() ? 1 : 0, unsigned(scene.ambientMode()));
  });
  server.on("/sync_time", HTTP_POST, [&]() {
    const int yy = server.arg("y").toInt();
    const int mo = server.arg("mo").toInt();
    const int dd = server.arg("d").toInt();
    const int hh = server.arg("h").toInt();
    const int mi = server.arg("mi").toInt();
    const int ss = server.arg("s").toInt();
    if (yy >= 2024 && yy <= 2099 && mo >= 1 && mo <= 12 && dd >= 1 && dd <= 31 &&
        hh >= 0 && hh <= 23 && mi >= 0 && mi <= 59 && ss >= 0 && ss <= 59) {
      writeRtcDateTime(uint16_t(yy), uint8_t(mo), uint8_t(dd), uint8_t(hh), uint8_t(mi), uint8_t(ss));
      rtcDate = {uint16_t(yy), uint8_t(mo), uint8_t(dd)};
      rtcMinutes = hh * 60 + mi;
      scene.applyCalendarDate(rtcDate);
      audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
      scene.applyClockMinutes(rtcMinutes, false);
      syncedPhoneClock = true;
      server.send(200, "text/plain", "SYNCED");
      Serial.printf("aquarium phone synced clock %04d-%02d-%02d %02d:%02d:%02d\n", yy, mo, dd, hh, mi, ss);
    } else {
      server.send(400, "text/plain", "bad time");
    }
  });
  server.on("/alarm", HTTP_POST, [&]() {
    const int on = server.arg("on").toInt();
    const int hh = server.arg("h").toInt();
    const int mi = server.arg("m").toInt();
    if (hh >= 0 && hh <= 23 && mi >= 0 && mi <= 59) {
      scene.setAlarm(on != 0, uint8_t(hh), uint8_t(mi));
      if (progressReady) {
        progressStore.putBool("alarm_on", scene.isAlarmEnabled());
        progressStore.putUShort("alarm_hm", static_cast<uint16_t>(scene.alarmMinutesOfDay()));
      }
      server.send(200, "text/plain", "OK");
      Serial.printf("aquarium phone saved alarm on=%d %02d:%02d\n", on != 0, hh, mi);
    } else {
      server.send(400, "text/plain", "bad alarm");
    }
  });
  server.on("/remote", HTTP_POST, [&]() {
    const String cmd = server.arg("cmd");
    const int id = server.arg("id").toInt();
    const int ex = server.arg("exit").toInt();
    if (cmd.length() > 0 && cmd.length() <= 16) {
      remoteCmd = cmd;
      remoteId = id;
      if (ex != 0) autoExitAtMs = millis() + 420;
      server.send(200, "text/plain", "OK");
      Serial.printf("aquarium phone remote cmd=%s id=%d exit=%d\n", cmd.c_str(), id, ex);
    } else {
      server.send(400, "text/plain", "bad cmd");
    }
  });
  server.on("/nickname", HTTP_POST, [&]() {
    const int sp = server.arg("sp").toInt();
    const String bitsHex = server.arg("bits");
    const String asciiArg = server.arg("ascii");
    const int nw = server.arg("w").toInt();
    const int nh = server.arg("h").toInt();
    size_t decoded = 0;
    if (bitsHex.length() >= 2 && nw > 0 && nw <= aquarium::Scene::FishNameW && nh > 0 && nh <= aquarium::Scene::FishNameH) {
      memset(scratch->nameBits, 0, sizeof(scratch->nameBits));
      decoded = aquarium::decodeHexBitmap(bitsHex.c_str(), scratch->nameBits, sizeof(scratch->nameBits));
    }
    const bool ok = (sp >= 0 && sp < aquarium::TotalSpeciesCount) &&
                    scene.setFishNickname(uint8_t(sp), decoded > 0 ? uint8_t(nw) : 0,
                                          decoded > 0 ? uint8_t(nh) : 0,
                                          decoded > 0 ? scratch->nameBits : nullptr, asciiArg.c_str());
    if (ok) {
      saveFishNicknamesNow();
      server.send(200, "text/plain", "OK");
      Serial.printf("aquarium phone saved nickname sp=%d total=%u\n", sp, scene.customFishNameCount());
    } else {
      server.send(400, "text/plain", "invalid nickname");
    }
  });
  server.on("/clear_nicks", HTTP_POST, [&]() {
    scene.clearFishNicknames();
    saveFishNicknamesNow();
    server.send(200, "text/plain", "CLEARED");
  });
  server.on("/backup.json", HTTP_GET, [&]() {
    const size_t n = aquarium::encodeBackupJson(scene, scratch->backupBuf, sizeof(scratch->backupBuf));
    if (n == 0) { server.send(500, "text/plain", "encode err"); return; }
    server.send(200, "application/json", scratch->backupBuf);
  });
  server.on("/restore", HTTP_POST, [&]() {
    const String body = server.arg("json");
    if (body.length() >= 40 && aquarium::restoreBackupJson(scene, body.c_str())) {
      restoredBackup = true;
      flushAllStateNow();
      server.send(200, "text/plain", "RESTORED");
      Serial.println("aquarium phone restored full backup JSON!");
    } else {
      server.send(400, "text/plain", "invalid backup");
    }
  });
  server.on("/hat", HTTP_POST, [&]() {
    const int sp = server.arg("sp").toInt();
    const int style = server.arg("style").toInt();
    if (sp >= 0 && sp < aquarium::TotalSpeciesCount &&
        style >= 0 && style < int(aquarium::Scene::HatStyleCount) &&
        scene.affectionStars(unsigned(sp)) >= 3) {
      scene.setSpeciesHat(unsigned(sp), uint8_t(style));
      if (progressReady) {
        progressStore.putBytes("hats", scene.allSpeciesHats(), aquarium::TotalSpeciesCount);
        scene.hatsDirty = false;
      }
      server.send(200, "text/plain", "OK");
      Serial.printf("aquarium phone set hat sp=%d style=%d\n", sp, style);
    } else {
      server.send(400, "text/plain", "invalid hat");
    }
  });
  server.on("/scenery", HTTP_POST, [&]() {
    const String act = server.arg("act");
    const int id = server.arg("id").toInt();
    bool ok = false;
    if (act == "prop" && id >= 0 && id < 8) {
      ok = scene.toggleProp(uint8_t(id));
    } else if (act == "charm" && id >= 0 && id < aquarium::SeabedCharmCount) {
      ok = scene.toggleCharm(uint8_t(id));
    } else if (act == "auto") {
      scene.toggleDailySceneryRotate();
      ok = true;
    } else if (act == "rand") {
      scene.randomizeSceneryOnly(true);
      ok = true;
    } else if (act == "all") {
      scene.toggleAllOrMinimalScenery();
      ok = true;
    }
    if (ok) {
      audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
      if (progressReady) {
        aquarium::SceneryStateRecord scnRec{};
        aquarium::encodeSceneryState(scene, scnRec);
        if (progressStore.putBytes("scenery", scnRec, sizeof(scnRec)) == sizeof(scnRec)) {
          scene.sceneryDirty = false;
        }
      }
      char resp[96];
      snprintf(resp, sizeof(resp), "{\"pm\":%u,\"cm\":%u,\"cu\":%u,\"ar\":%d}",
               unsigned(scene.propMask()), unsigned(scene.equippedCharms()),
               unsigned(scene.unlockedCharms), scene.dailySceneryRotateEnabled() ? 1 : 0);
      server.send(200, "application/json", resp);
      Serial.printf("aquarium phone scenery act=%s id=%d pm=0x%02x cm=0x%x ar=%d\n",
                    act.c_str(), id, unsigned(scene.propMask()), unsigned(scene.equippedCharms()),
                    scene.dailySceneryRotateEnabled() ? 1 : 0);
    } else {
      server.send(400, "text/plain", "invalid scenery");
    }
  });
  server.on("/photo.bmp", HTTP_GET, [&]() {
    const uint16_t *src = nullptr;
    if (server.hasArg("live") && presentFrame) {
      const auto pwr = power.status();
      aquarium::drawAquarium(presentFrame, scene, &pwr);
      src = presentFrame;
    } else if (server.hasArg("slot")) {
      src = getPolaroidSlot(server.arg("slot").toInt());
    }
    if (!src) src = getPolaroidSlot(0);
    if (!src) src = frame;
    if (!src) { server.send(503, "text/plain", "no frame"); return; }
    uint8_t hdr[aquarium::BmpHeaderSize];
    aquarium::encodeBmpHeader24(hdr, aquarium::W, aquarium::H);
    const size_t totalLen = aquarium::BmpHeaderSize + size_t(aquarium::W * 3) * size_t(aquarium::H);
    server.setContentLength(totalLen);
    server.send(200, "image/bmp", "");
    WiFiClient client = server.client();
    client.write(hdr, aquarium::BmpHeaderSize);
    for (int y = 0; y < aquarium::H && client.connected(); ++y) {
      aquarium::encodeRgb565RowToBgr24(src + y * aquarium::W, scratch->bmpRow, aquarium::W);
      client.write(scratch->bmpRow, aquarium::W * 3);
      if ((y & 15) == 15) yield();
    }
  });
  server.on("/note", HTTP_POST, [&]() {
    const String bitsHex = server.arg("bits");
    const String asciiArg = server.arg("ascii");
    const int nw = server.arg("w").toInt();
    const int nh = server.arg("h").toInt();
    size_t decoded = 0;
    if (bitsHex.length() >= 2 && nw > 0 && nw <= aquarium::Scene::BottleNoteW && nh > 0 && nh <= aquarium::Scene::BottleNoteH) {
      memset(scratch->noteBits, 0, sizeof(scratch->noteBits));
      decoded = aquarium::decodeHexBitmap(bitsHex.c_str(), scratch->noteBits, sizeof(scratch->noteBits));
    }
    const bool ok = scene.appendCustomBottleNote(
        decoded > 0 ? uint8_t(nw) : 0,
        decoded > 0 ? uint8_t(nh) : 0,
        decoded > 0 ? scratch->noteBits : nullptr,
        asciiArg.c_str());
    if (ok) {
      wroteNewNote = true;
      saveBottleNotesNow();
      server.send(200, "text/plain; charset=utf-8", "OK");
      Serial.printf("aquarium phone studio saved bottle note count=%u\n", scene.customBottleNoteCount());
    } else {
      server.send(400, "text/plain", "invalid note");
    }
  });
  server.on("/clear_notes", HTTP_POST, [&]() {
    scene.clearCustomBottleNotes();
    saveBottleNotesNow();
    server.send(200, "text/plain", "CLEARED");
  });
  server.begin();
  Serial.printf("aquarium Phone Studio 3.0 live at http://%s (ap=%d gallery=%u)\n",
                urlBuf, usingAp, unsigned(polaroidGalleryCount));

  const uint32_t startMs = millis();
  uint32_t lastDrawMs = 0;
  float anim = scene.time;
  while (millis() - startMs < 180000UL) {
    feedWdt();
    server.handleClient();
    const uint32_t now = millis();
    if (autoExitAtMs && int32_t(now - autoExitAtMs) >= 0) break;
    if (frame && (lastDrawMs == 0 || now - lastDrawMs >= 85)) {
      lastDrawMs = now;
      anim += 0.085f;
      aquarium::drawPhoneStudioOverlay(frame, anim, urlBuf, hintBuf);
      LCD_DrawLandscape(frame);
    }
    if (touchReady && now - startMs >= 800 && Touch2_Read_Data()) {
      uint16_t rx = 0, ry = 0;
      uint8_t pts = 0;
      if (Touch2_Get_XY(&rx, &ry, nullptr, &pts, 1) && pts > 0) break;
    }
    const auto pev = power.update(now);
    if (pev == aquarium::PowerEvent::ToggleScreen || pev == aquarium::PowerEvent::RequestShutdown) break;
    delay(8);
  }
  server.stop();
  free(scratch);
  if (usingAp) WiFi.softAPdisconnect(true);
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF); // Back to strict 0 Wi-Fi standby power!
  allocHotSramCaches();
  // Apply any queued Phone Studio 3.0 remote showcase command right as we return to the live tank!
  if (remoteCmd == "wonder" && remoteId >= 0 && remoteId < aquarium::WonderKindCount) {
    scene.replayWonder(uint8_t(remoteId));
  } else if (remoteCmd == "fairy") {
    scene.dropFairyTreat(112.0f, 44.0f);
    scene.dropFairyTreat(160.0f, 38.0f);
    scene.dropFairyTreat(208.0f, 46.0f);
  } else if (remoteCmd == "airstone") {
    scene.cycleAirStoneMode();
    if (progressReady) progressStore.putUChar("air_m", scene.airStoneLevel());
  } else if (remoteCmd == "snap") {
    scene.callFishToGlass(160.0f, 118.0f);
  } else if (remoteCmd == "theme" && remoteId >= 0 && remoteId < aquarium::TankThemeCount) {
    scene.setTheme(static_cast<aquarium::TankTheme>(remoteId));
    if (progressReady) {
      progressStore.putUChar("theme", uint8_t(remoteId));
      progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
    }
  } else if (remoteCmd == "alarmtest") {
    scene.triggerAlarmNow();
  } else if (remoteCmd == "boat") {
    scene.spawnPaperBoat();
  } else if (remoteCmd == "snail") {
    scene.setPropMask(uint8_t(scene.propMask() | aquarium::Scene::PropSnail), true);
    scene.summonSnailToWall(0);
  } else if (remoteCmd == "snailfront") {
    scene.setPropMask(uint8_t(scene.propMask() | aquarium::Scene::PropSnail), true);
    scene.summonSnailToFrontGlass();
  } else if (remoteCmd == "randscenery") {
    scene.randomizeSceneryOnly(true);
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  } else if (remoteCmd == "bloom") {
    scene.bloomPlantNow(0);
  } else if (remoteCmd == "eggs") {
    scene.spawnEggClutch(1);
  } else if (remoteCmd == "resetlayout") {
    scene.resetDefaultLayout();
  } else if (remoteCmd == "nightlight") {
    scene.setPureView(scene.isNightlightMode() ? aquarium::PureViewMode::Off : aquarium::PureViewMode::Nightlight);
    if (progressReady) progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView()));
  } else if (remoteCmd == "nltone") {
    scene.setPureView(aquarium::PureViewMode::Nightlight);
    scene.cycleNightlightColorTone();
    if (progressReady) {
      progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView()));
      progressStore.putUChar("nl_tone", scene.nightlightColorTone());
      scene.nightlightToneDirty = false;
    }
  } else if (remoteCmd == "lotus") {
    scene.bloomLotusNow();
  } else if (remoteCmd == "juke") {
    jukeTrackIdx = uint8_t(remoteId % 6);
    scene.setAmbientMode(aquarium::AmbientMode::Jukebox);
    if (progressReady) progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode()));
    jukeLoaded = false;
  }
  audio.resume(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  if (remoteCmd == "juke" && audioPackReadyFlag) {
    loadJukeboxTrackNow(jukeTrackIdx, true);
  } else if (remoteCmd == "sfx" && audioPackReadyFlag) {
    playFfatSfxNow(uint8_t(remoteId % 4));
  }
  if (wroteNewNote && remoteCmd.length() == 0) {
    // Reward the user right away with a floating Drift Bottle containing their fresh whisper note!
    scene.spawnWonder(aquarium::WonderType::Bottle);
  }
  if (restoredBackup) {
    scene.showBackupRestoredBanner();
  } else if (syncedPhoneClock && remoteCmd.length() == 0) {
    scene.showStudioSyncedBanner();
  }
  Serial.println("aquarium Phone Studio closed (WiFi OFF)");
  lastActivityMs = millis();
  lastFrameUs = micros();
}

static bool rtcRead(uint8_t reg, uint8_t *data, size_t count) {
  constexpr uint8_t Address = 0x51;
  Wire.beginTransmission(Address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(Address, count) != count) {
    return false;
  }
  for (size_t i = 0; i < count; ++i) data[i] = static_cast<uint8_t>(Wire.read());
  return true;
}

static void updateDaylight(bool initialSync = false);

static void performSoftCacheReset() {
  // Soft Reset: clears fish feeding/collection/guide/wonders/layout/stats/pins/daily-goals,
  // while preserving Wi-Fi credentials, calibrated RTC clock & weather, IMU axes, and user volume/brightness preferences!
  if (progressReady) {
    progressStore.remove("progress");
    progressStore.remove("collection");
    progressStore.remove("wonders");
    progressStore.remove("stats");
    progressStore.remove("layout");
    progressStore.remove("chest_x");
    progressStore.remove("air_x");
    progressStore.remove("air_m");
    progressStore.remove("guide_page");
    progressStore.remove("pinned_mask");
    progressStore.remove("dg_date");
    progressStore.remove("dg_mask");
    progressStore.remove("last_fed_d");
    progressStore.remove("last_pearl_d");
    progressStore.remove("dig_d");
    progressStore.remove("dig_m");
    progressStore.remove("f_tot_m");
    progressStore.remove("f_tod_c");
    progressStore.remove("f_tod_d");
    progressStore.remove("hats");
    progressStore.remove("crab_hat");
    for (int ni = 0; ni < aquarium::Scene::MaxBottleNotes; ++ni) {
      char key[10];
      snprintf(key, sizeof(key), "bnote%d", ni);
      progressStore.remove(key);
    }
    for (int fi = 0; fi < aquarium::Scene::MaxCustomFishNames; ++fi) {
      char key[10];
      snprintf(key, sizeof(key), "fname%d", fi);
      progressStore.remove(key);
    }
    progressStore.remove("badges_m");
    progressStore.remove("wishes_c");
    progressStore.remove("eco_v1");
    progressStore.remove("scenery");
  }
  // Construct directly in global BSS storage via placement-new to avoid pinning a ~5.5 KB temporary Scene on stack!
  new (&scene) aquarium::Scene(esp_random());
  if (bgCache) scene.setBackgroundCache(bgCache);
  if (fishSpriteBuf) scene.setFishSpriteCache(fishSpriteBuf, aquarium::Scene::fishSpriteCachePixels());
  if (propSpriteBuf) scene.setPropSpriteCache(propSpriteBuf, aquarium::Scene::propSpriteCachePixels());
  loadProgress();
  updateDaylight(true);
  guide.close();
  guide.setPage(0);
  recordedMeals = 0;
  progressDirty = false;
  scene.collectionDirty = false;
  scene.wonderDirty = false;
  scene.statsDirty = false;
  scene.layoutDirty = false;
  scene.sceneryDirty = false;
  scene.pinnedDirty = false;
  scene.dailyGoalsDirty = false;
  scene.lastFedDirty = false;
  scene.lastPearlDirty = false;
  scene.digestStampDirty = false;
  scene.showCacheClearedBanner();
  audio.setMuted(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::ChimeBell);
  Serial.printf("aquarium soft cache reset! fish=%u meals=%lu unlocked=0x%x days=%u wifi=%s\n",
                scene.fishCount(), (unsigned long)scene.meals, scene.unlockedHidden,
                unsigned(scene.companionDays), wifiSsid[0] ? wifiSsid : "(none)");
}

static void pollImuCalibration() {
  if (!Serial.available()) return;
  const int command = Serial.read();
  if (command == 'T' || command == 'C') {
    // Serial RTC sync: supports "THH:MM" OR "TYYYY-MM-DD HH:MM" (or "CYYYY-MM-DD HH:MM")!
    char buf[24]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 150) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    int yy = 0, mo = 0, dd = 0, hh = -1, mm = -1;
    if (sscanf(buf, "%d-%d-%d %d:%d", &yy, &mo, &dd, &hh, &mm) == 5 &&
        yy >= 2024 && yy <= 2099 && mo >= 1 && mo <= 12 && dd >= 1 && dd <= 31 &&
        hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59) {
      const bool ok = writeRtcDateTime(uint16_t(yy), uint8_t(mo), uint8_t(dd), uint8_t(hh), uint8_t(mm), 0);
      rtcDate = {uint16_t(yy), uint8_t(mo), uint8_t(dd)};
      rtcMinutes = hh * 60 + mm;
      scene.applyCalendarDate(rtcDate);
      audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
      scene.applyClockMinutes(rtcMinutes, false);
      Serial.printf("rtc date synced %04d-%02d-%02d %02d:%02d ok=%d days=%u quiet=%d\n",
                    yy, mo, dd, hh, mm, ok, unsigned(scene.companionDays), scene.isQuiet());
    } else if (sscanf(buf, "%d:%d", &hh, &mm) == 2 && hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59) {
      const bool ok = writeRtcDateTime(0, 0, 0, uint8_t(hh), uint8_t(mm), 0);
      rtcMinutes = hh * 60 + mm;
      scene.applyClockMinutes(rtcMinutes, false);
      Serial.printf("rtc synced %02d:%02d ok=%d quiet=%d\n", hh, mm, ok, scene.isQuiet());
    }
    return;
  }
  if (command == 'E') {
    // External live weather push: "E<tempC>,<weatherKind>" (0=Unknown,1=Clear,2=Cloudy,3=Rain,4=Snow)
    char buf[16]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 120) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    int tc = -128, wk = 0;
    if (sscanf(buf, "%d,%d", &tc, &wk) >= 1 && tc >= -60 && tc <= 65 && wk >= 0 && wk <= 5) {
      scene.setLiveWeather(static_cast<int8_t>(tc), static_cast<aquarium::WeatherKind>(wk));
      if (progressReady) {
        progressStore.putChar("temp_c", static_cast<int8_t>(tc));
        progressStore.putUChar("weather_k", static_cast<uint8_t>(wk));
      }
      Serial.printf("weather pushed temp=%dC kind=%d\n", tc, wk);
    }
    return;
  }
  if (command == 'F') {
    // PC Companion daily forecast push: "F<minC>,<maxC>,<rainPct>"
    char buf[24]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 120) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    int tMin = -128, tMax = -128, rPct = -1;
    if (sscanf(buf, "%d,%d,%d", &tMin, &tMax, &rPct) >= 2 &&
        tMin >= -60 && tMin <= 65 && tMax >= -60 && tMax <= 65) {
      scene.setDailyForecast(static_cast<int8_t>(tMin), static_cast<int8_t>(tMax),
                             (rPct >= 0 && rPct <= 100) ? static_cast<int8_t>(rPct) : int8_t(-1));
      if (progressReady) {
        progressStore.putChar("t_min_c", scene.dailyTempMinC());
        progressStore.putChar("t_max_c", scene.dailyTempMaxC());
        progressStore.putChar("rain_p", scene.dailyRainProbPct());
      }
      Serial.printf("forecast pushed min=%dC max=%dC rain=%d%%\n", tMin, tMax, rPct);
    }
    return;
  }
  if (command == 'Q' || command == 'q') {
    // v24.0 Instant PC Companion Hardware & Ecosystem Telemetry Query ("Q")
    const auto pwr = power.status();
    Serial.printf(
        "aquarium status {\"fw\":\"V33.1\",\"fps\":%.1f,\"cpu\":%lu,\"vbat\":%.2f,\"pct\":%d,\"usb\":%d,\"eco\":%d,"
        "\"bright\":%u,\"vol\":%u,\"muted\":%d,\"amb\":%u,\"temp\":%d,\"days\":%u,\"meals\":%lu,\"fish\":%u,"
        "\"heap\":%u,\"psram\":%u}\n",
        double(diagFps), static_cast<unsigned long>(currentCpuMhz), double(pwr.voltage), int(pwr.percent),
        pwr.usbPowered ? 1 : 0, pwr.ecoMode ? 1 : 0, unsigned(scene.brightness()), unsigned(scene.volume()),
        scene.isMuted() ? 1 : 0, unsigned(scene.ambientMode()), int(scene.realTemperatureC()),
        unsigned(scene.companionDays), static_cast<unsigned long>(scene.meals), unsigned(scene.fishCount()),
        unsigned(ESP.getFreeHeap()), unsigned(ESP.getFreePsram()));
    return;
  }
  if (command == 'P') {
    // v28.0 Lossless Live Framebuffer Screenshot over USB ("P" -> AQUA_SHOT 320 240 + 153600 LE RGB565 bytes)
    waitLcdIdle();
    const uint16_t *shotSrc = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
    if (!shotSrc) {
      Serial.println("AQUA_SHOT_ERR");
      return;
    }
    Serial.printf("AQUA_SHOT %d %d\n", aquarium::W, aquarium::H);
    Serial.flush();
    const uint8_t *raw = reinterpret_cast<const uint8_t *>(shotSrc);
    const size_t totalBytes = size_t(aquarium::W) * size_t(aquarium::H) * sizeof(uint16_t);
    size_t sent = 0;
    const uint32_t tStart = millis();
    while (sent < totalBytes && (millis() - tStart) < 6000UL) {
      const size_t chunk = std::min<size_t>(512u, totalBytes - sent);
      const size_t w = Serial.write(raw + sent, chunk);
      if (w > 0) {
        sent += w;
      } else {
        delay(1);
      }
      esp_task_wdt_reset();
    }
    Serial.flush();
    Serial.print("\nAQUA_SHOT_END\n");
    Serial.flush();
    return;
  }
  if (command == 'N') {
    // PC Companion Messenger Fish Notification: "N" or "NBUILD OK"
    char buf[18]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 120) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    scene.triggerMessengerNotice(buf);
    lastActivityMs = millis();
    Serial.printf("aquarium pc_messenger tag='%s'\n", buf);
    return;
  }
  if (command == 'W') {
    // Configure on-demand Wi-Fi credentials: "W<SSID>|<PASS>" (empty "W|" clears credentials)
    char buf[108]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 240) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    char *sep = strchr(buf, '|');
    if (sep) {
      *sep = '\0';
      aquarium::rotateDualWifiCredentials(wifiSsid, sizeof(wifiSsid), wifiPass, sizeof(wifiPass),
                                          wifiSsid2, wifiPass2, buf, sep + 1);
      if (progressReady) {
        progressStore.putString("wifi_ssid", wifiSsid);
        progressStore.putString("wifi_pass", wifiPass);
        progressStore.putString("wifi_ssid2", wifiSsid2);
        progressStore.putString("wifi_pass2", wifiPass2);
      }
      scene.setNetworkInfo(wifiSsid, -1);
      Serial.printf("wifi config saved ssid=%s bak=%s (pass len=%u)\n",
                    wifiSsid, wifiSsid2[0] ? wifiSsid2 : "-", unsigned(strlen(wifiPass)));
      if (wifiSsid[0]) { pendingNetSync = true; netSyncInteractive = true; }
    }
    return;
  }
  if (command == 'V') {
    // Quick serial volume calibration (e.g. "V50"): sets volume % and persists to NVS.
    char buf[8]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 80) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    const int v = atoi(buf);
    if (v >= 0 && v <= 100) {
      scene.setVolume(static_cast<uint8_t>(v));
      audio.setMuted(scene.isMuted());
      audio.setVolume(scene.volume());
      if (progressReady) {
        progressStore.putBool("muted", scene.isManualMuted());
        progressStore.putUChar("volume", scene.storedVolume());
      }
      Serial.printf("volume set vol=%u muted=%d\n", scene.volume(), scene.isMuted());
    }
    return;
  }
  if (command == 'S') {
    pendingNetSync = true;
    netSyncInteractive = true;
    return;
  }
  if (command == 'X') {
    performSoftCacheReset();
    return;
  }
  if (!imuReady) return;
  if (command == 'Z') {
    motion.recenter();
    Serial.println("imu neutral reset");
    return;
  }
  if (command != 'R' && command != 'D') return;
  const int8_t capturedAxis = motion.captureDownhillAxis();
  if (!capturedAxis) {
    Serial.println("imu calibration: hold the requested edge downward more steeply");
    return;
  }
  if (command == 'R') {
    pendingRight = capturedAxis;
    Serial.printf("imu calibration: screen right=%d; capture screen down with D\n", pendingRight);
    return;
  }
  const aquarium::ScreenAxes candidate{pendingRight, capturedAxis};
  if (!motion.setAxes(candidate)) {
    Serial.println("imu calibration: capture distinct right and down axes (R then D)");
    return;
  }
  screenAxes = candidate;
  pendingRight = 0;
  const bool saved = progressReady
      && progressStore.putBytes("imu_axes", &screenAxes, sizeof(screenAxes)) == sizeof(screenAxes);
  Serial.printf("imu calibration applied right=%d down=%d saved=%d; return to rest and send Z\n",
                screenAxes.right, screenAxes.down, saved);
}

static void updateDaylight(bool initialSync) {
  uint8_t control = 0;
  uint8_t dt[7]{};
  bool readOk = false;
  for (int attempt = 0; attempt < 2 && !readOk; ++attempt) {
    if (attempt > 0) delay(2);
    readOk = rtcRead(0, &control, 1) && !(control & 0x22) && rtcRead(4, dt, sizeof(dt));
  }
  if (readOk) {
    const int m = aquarium::clockMinutes(dt[0], dt[1], dt[2]);
    if (m >= 0) rtcMinutes = m;
    const auto d = aquarium::decodeRtcDate(dt[3], dt[5], dt[6]);
    if (d.valid()) rtcDate = d;
  } else if (initialSync) {
    rtcMinutes = -1;
    rtcDate = {};
  }
  scene.applyCalendarDate(rtcDate);
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  scene.applyClockMinutes(rtcMinutes, initialSync);
  if (initialSync) scene.triggerDailyGreeting();
  lastClockMs = millis();
}

static void flushAllStateNow() {
  if (!progressReady) return;
  aquarium::ProgressRecord record;
  aquarium::encodeProgress(scene, record);
  progressStore.putBytes("progress", record, sizeof(record));
  progressDirty = false;
  aquarium::CollectionRecord collection;
  aquarium::encodeCollection(scene, collection);
  progressStore.putBytes("collection", collection, sizeof(collection));
  scene.collectionDirty = false;
  aquarium::WonderRecord wrec;
  aquarium::encodeWonders(scene, wrec);
  progressStore.putBytes("wonders", wrec, sizeof(wrec));
  scene.wonderDirty = false;
  aquarium::StatsRecord srec;
  aquarium::encodeStats(scene, srec);
  progressStore.putBytes("stats", srec, sizeof(srec));
  scene.statsDirty = false;
  aquarium::LayoutRecord lrec;
  aquarium::encodeLayout(scene, lrec);
  progressStore.putBytes("layout", lrec, sizeof(lrec));
  progressStore.putShort("chest_x", static_cast<int16_t>(scene.chestPositionX() + 0.5f));
  progressStore.putShort("air_x", static_cast<int16_t>(scene.airStonePositionX() + 0.5f));
  progressStore.putUChar("air_m", scene.airStoneLevel());
  scene.layoutDirty = false;
  progressStore.putUInt("pinned_mask", scene.pinnedMask());
  scene.pinnedDirty = false;
  progressStore.putUInt("dg_date", scene.dailyGoalDate());
  progressStore.putUChar("dg_mask", scene.dailyGoalMask());
  scene.dailyGoalsDirty = false;
  progressStore.putBytes("hats", scene.allSpeciesHats(), aquarium::TotalSpeciesCount);
  scene.hatsDirty = false;
  progressStore.putUChar("badges_m", scene.milestoneBadgesMask());
  progressStore.putUShort("wishes_c", scene.starWishCount());
  scene.badgesDirty = false;
  aquarium::EcoRecord erec{};
  aquarium::encodeEco(scene, erec);
  progressStore.putBytes("eco_v1", erec, sizeof(erec));
  scene.ecoDirty = false;
  progressStore.putUChar("nl_tone", scene.nightlightColorTone());
  scene.nightlightToneDirty = false;
  aquarium::FocusWeekRecord fwRec{};
  aquarium::encodeFocusWeek(scene, fwRec);
  progressStore.putBytes("focus_7d", fwRec, sizeof(fwRec));
  scene.focusWeekDirty = false;
  aquarium::SceneryStateRecord scnRec{};
  aquarium::encodeSceneryState(scene, scnRec);
  progressStore.putBytes("scenery", scnRec, sizeof(scnRec));
  scene.sceneryDirty = false;
  progressStore.putUChar("juke_tr", jukeTrackIdx);
  saveBottleNotesNow();
  saveFishNicknamesNow();
  progressStore.putBool("quiet", scene.isQuiet());
  progressStore.putBool("muted", scene.isManualMuted());
  progressStore.putUChar("volume", scene.storedVolume());
  progressStore.putBool("ambient", scene.isAmbientSound());
  progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode()));
  progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView()));
  progressStore.putUChar("clock_sty", static_cast<uint8_t>(scene.bigClockStyle()));
  progressStore.putBool("glass_mist", scene.isGlassMistEnabled());
  progressStore.putUChar("hydrate_m", scene.hydrateMinutes());
  progressStore.putBool("auto_day", scene.isAutoDayNight());
  progressStore.putBool("auto_dim", scene.isAutoDimEnabled());
  progressStore.putBool("alarm_on", scene.isAlarmEnabled());
  progressStore.putUShort("alarm_hm", static_cast<uint16_t>(scene.alarmMinutesOfDay()));
  progressStore.putBool("show_clock", scene.isBubbleClockShown());
  progressStore.putBool("hr_chime", scene.isHourlyChimeEnabled());
  progressStore.putUInt("f_tot_m", scene.totalFocusMinutes);
  progressStore.putUShort("f_tod_c", scene.todayFocusCount);
  progressStore.putUInt("f_tod_d", scene.todayFocusDate);
  progressStore.putUChar("auto_sleep", scene.autoSleepMinutes());
  progressStore.putUChar("theme", static_cast<uint8_t>(scene.theme()));
  progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
  if (scene.lastFedDate() >= 20240101u) progressStore.putUInt("last_fed_d", scene.lastFedDate());
  if (scene.lastPearlDate() >= 20240101u) progressStore.putUInt("last_pearl_d", scene.lastPearlDate());
  if (scene.digestDate() >= 20240101u && scene.digestMinutes() >= 0) {
    progressStore.putUInt("dig_d", scene.digestDate());
    progressStore.putShort("dig_m", scene.digestMinutes());
  }
  progressStore.putUChar("day_bright", scene.dayBrightnessValue());
  progressStore.putUChar("night_bright", scene.nightBrightnessValue());
  progressStore.putUInt("guide_page", guide.page());
  if (rtcMinutes >= 0) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
  Serial.println("aquarium state & settings saved for shutdown");
}

static void executeSafeShutdown(const char *reason, bool silent = false) {
  Serial.printf("aquarium safe shutdown triggered reason=%s silent=%d\n", reason, silent ? 1 : 0);
  bootFadeActive = false;
  if (bgNetSyncRunning) bgNetSyncCancel = true;
  waitLcdIdle();
  // 1. Immediately persist aquarium state & system settings.
  flushAllStateNow();
  // 2. Play cozy goodnight lullaby & cute shutdown animation (skipped during silent ScreenOff low-battery save!).
  if (!silent) {
    const bool wasSleeping = power.currentMode() == aquarium::PowerMode::ScreenOff;
    if (wasSleeping) LCD_Sleep(false);
    const uint8_t startBright = std::max<uint8_t>(22, scene.brightness());
    if (!scene.isMuted() && scene.volume() > 0) {
      audio.resume(false);
      audio.setVolume(scene.volume());
      audio.play(aquarium::SoundEvent::Shutdown);
    }
    if (frame) {
      constexpr int AnimFrames = 48; // ~1.6s smooth goodnight animation
      for (int f = 0; f < AnimFrames; ++f) {
        const float prog = float(f) / float(AnimFrames - 1);
        aquarium::drawShutdownAnimation(frame, prog, scene.time + f * 0.033f, &scene);
        LCD_DrawLandscape(frame);
        const float bl = prog > 0.60f
            ? float(startBright) * (1.0f - (prog - 0.60f) / 0.40f)
            : float(startBright);
        Set_Backlight_Fine(bl);
        delay(33);
      }
    }
  }
  // 3. Stop audio, turn off backlight, wait briefly if background Wi-Fi is still shutting down, & sleep LCD.
  audio.stop();
  Set_Backlight(0);
  appliedBrightness = 0;
  cancelAndWaitBgNetSync(1500);
  LCD_Sleep(true);
  // 4. Release BAT_Control (GPIO7=LOW). Cuts power on pure battery; enters UsbStandby on USB!
  Serial.println("aquarium releasing BAT_Control=LOW (pure battery cuts power; USB enters standby)");
  Serial.flush();
  screenOffSinceMs = millis();
  power.releasePowerHold();
  Serial.println("aquarium still powered -> USB standby (press Key_BAT to wake)");
}

void setup() {
  const uint32_t bootT0 = millis();
  // CRITICAL: Latch BAT_Control (GPIO7=HIGH) immediately on boot before anything else runs,
  // so releasing Key_BAT on pure battery power never drops VCC during startup.
  power.latchEarly();
  // Keep LCD backlight completely dark until ALL hardware & Frame 1 are ready (zero static freeze!).
  pinMode(LCD_Backlight_PIN, OUTPUT);
  digitalWrite(LCD_Backlight_PIN, LOW);
  // Start touch controller hardware reset early so its 100ms LOW + 500ms HIGH recovery overlaps LCD_Init()!
  TOUCH2_BeginReset();
  Serial.begin(115200);
  power.begin();
  // Construct directly in global BSS storage via placement-new to avoid pinning a ~5.5 KB temporary Scene on setup()'s stack!
  new (&scene) aquarium::Scene(esp_random());
  const bool restored = loadProgress();
  // Prefer fast zero-wait internal SRAM for the 153 KB framebuffer (avoids Flash/PSRAM cache thrash);
  // fall back cleanly to OPI PSRAM if internal heap is fragmented.
  frame = static_cast<uint16_t *>(heap_caps_malloc(
      aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (!frame) {
    frame = static_cast<uint16_t *>(heap_caps_malloc(
        aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  }
  bgCache = static_cast<uint16_t *>(heap_caps_malloc(
      aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (bgCache) scene.setBackgroundCache(bgCache);
  presentFrame = static_cast<uint16_t *>(heap_caps_malloc(
      aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  frameZeroCopySwap = (frame != nullptr && presentFrame != nullptr && !esp_ptr_internal(frame));
  // Cache all fish & prop sprites in OPI PSRAM (active 6 species comfortably fit in ESP32-S3's 32KB L1 D-cache!),
  // reclaiming ~65 KB of internal SRAM for rock-solid Wi-Fi / WebServer / DMA headroom!
  const size_t fishPx = aquarium::Scene::fishSpriteCachePixels();
  fishSpriteBuf = static_cast<uint32_t *>(heap_caps_malloc(fishPx * sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!fishSpriteBuf) {
    fishSpriteBuf = static_cast<uint32_t *>(heap_caps_malloc(fishPx * sizeof(uint32_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  }
  if (fishSpriteBuf) scene.setFishSpriteCache(fishSpriteBuf, fishPx);
  const size_t propPx = aquarium::Scene::propSpriteCachePixels();
  propSpriteBuf = static_cast<uint32_t *>(heap_caps_malloc(propPx * sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (propSpriteBuf) scene.setPropSpriteCache(propSpriteBuf, propPx);
  allocHotSramCaches();

  // Release CST3530 reset HIGH now so its 500ms boot window overlaps completely with LCD_Init()'s ~510ms!
  TOUCH2_ReleaseReset();
  LCD_Init();
  // v19.0 Silky Crayon Cold-Boot Progress Bar: light gently right after LCD_Init so FFat/Album/Audio mount feels alive!
  const uint8_t bootBl = scene.isNightlightMode()
      ? 14u : std::min<uint8_t>(36u, std::max<uint8_t>(16u, scene.dayBrightnessValue()));
  if (frame) {
    aquarium::drawBootProgressScreen(frame, 0.35f, 0);
    LCD_DrawLandscape(frame);
    LCD_Backlight = bootBl;
    Backlight_Init();
    smoothBrightness = float(bootBl);
    appliedBrightness = bootBl;
    appliedDuty10 = aquarium::perceptualBacklightDuty10Bit(smoothBrightness);
  }

  for (int gi = 0; gi < PolaroidGalleryCap; ++gi) {
    polaroidGallery[gi] = static_cast<uint16_t *>(heap_caps_malloc(
        aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  }
  const bool ffatOk = polaroidStore.begin();
  if (frame) {
    aquarium::drawBootProgressScreen(frame, 0.62f, 1);
    LCD_DrawLandscape(frame);
  }
  if (ffatOk) {
    polaroidStore.loadAll(polaroidGallery, polaroidMetas, polaroidGalleryCount, polaroidGalleryHead, polaroidTotalShots);
    jukePsramBuf = static_cast<uint8_t *>(heap_caps_malloc(aquarium::AudioFlashStore::MaxTrackBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    sfxPsramBuf = static_cast<uint8_t *>(heap_caps_malloc(aquarium::AudioFlashStore::MaxSfxBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (audioStore.begin()) {
      if (audioStore.isPackBaked()) {
        audioPackReadyFlag = true;
      } else {
        audioBakerRunning = true;
        xTaskCreatePinnedToCore(audioBakerTask, "aq_abake", 4096, nullptr, 1, nullptr, 0);
      }
    }
  }
  fadeFrame = static_cast<uint16_t *>(heap_caps_malloc(
      aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (presentFrame) {
    lcdStartSem = xSemaphoreCreateBinary();
    lcdDoneSem = xSemaphoreCreateBinary();
    if (lcdStartSem && lcdDoneSem) {
      xSemaphoreGive(lcdDoneSem);
      if (xTaskCreatePinnedToCore(lcdDisplayTask, "lcd_spi", 4096, nullptr, 1, nullptr, 0) == pdPASS) {
        lcdAsyncReady = true;
      }
    }
  }
  if (frame) {
    aquarium::drawBootProgressScreen(frame, 0.90f, 2);
    LCD_DrawLandscape(frame);
  }
  Wire.begin(11, 10, 400000); // 400 kHz Fast-Mode I2C for QMI8658C IMU & PCF85063A RTC (cuts per-frame IMU read 4x!)
  Wire.setTimeOut(10);
  imuReady = imu.begin();
  updateDaylight(true); // Sync RTC clock, date, day/night sky & daily greeting BEFORE rendering Frame 1!
  touchReady = TOUCH2_FinishInit();
  audioReady = audio.begin();
  audio.setMuted(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
  audio.setRainLevel(scene.rainAudioLevel());
  audio.setWhalePresence(scene.whaleAudioPresence());
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);

  // Render accurate Frame 1 seamlessly replacing the 90% boot progress card, then ease brightness smoothly to target!
  const auto pwr = power.status();
  if (frame) {
    aquarium::drawAquarium(frame, scene, &pwr);
    LCD_DrawLandscape(frame);
    ++totalFrames;
    bootFadeStartBrightness = appliedBrightness;
    bootFadeActive = true;
    bootFadeStartMs = millis();
  }
  Serial.printf("aquarium imu=%s axes=%d,%d audio=%s muted=%d vol=%u ambient=%d fish=%u vbat=%.2fV pct=%d usb=%d key_boot=%d\n",
                imuReady ? "QMI8658C" : "unavailable", screenAxes.right, screenAxes.down,
                audioReady ? "PCM5101" : "unavailable", scene.isMuted(), scene.volume(), scene.isAmbientSound(),
                scene.fishCount(), pwr.voltage, int(pwr.percent), pwr.usbPowered ? 1 : 0, power.bootedFromBatteryKey() ? 1 : 0);
  Serial.printf("aquarium boot setup_ms=%lu reset=%d psram=%u framebuffer=%s fcache=%d pcache=%d ffat=%d album=%u touch=%s rtc_min=%d progress=%s\n",
                (unsigned long)(millis() - bootT0), esp_reset_reason(), ESP.getPsramSize(),
                frame ? "ok" : "unavailable",
                fishSpriteBuf != nullptr, propSpriteBuf != nullptr,
                polaroidStore.isReady() ? 1 : 0, unsigned(polaroidGalleryCount),
                touchReady ? "CST3530" : "unavailable", rtcMinutes,
                restored ? "restored" : progressReady ? "default" : "unavailable");
  // v21.0 7x24 Hardware Task Watchdog (15s timeout on loopTask -> automatic recovery from any rare bus hang!)
  {
    const esp_task_wdt_config_t wdtCfg = {15000, 0, true};
    esp_err_t we = esp_task_wdt_reconfigure(&wdtCfg);
    if (we == ESP_ERR_INVALID_STATE) we = esp_task_wdt_init(&wdtCfg);
    if (we == ESP_OK && esp_task_wdt_add(nullptr) == ESP_OK) wdtActive = true;
  }
  lastFrameUs = micros();
  lastReportMs = lastActivityMs = millis();
}

static void enterScreenOffCleanly(const char *reason, bool byFlip, uint32_t nowMs, uint16_t fadeMs = 280) {
  Serial.printf("aquarium screen OFF (%s)\n", reason);
  flipSlept = byFlip;
  bootFadeActive = false;
  screenOffSinceMs = nowMs;
  criticalBatSinceMs = 0;
  touchWake.reset();
  motion.consumeDoubleKnock();
  motion.consumeGentleKnock();
  guide.cancel();
  dragGesture.cancel(scene);
  // Immediately flush any pending NVS progress before sleeping so battery removal never loses recent changes!
  saveProgressIfDue(nowMs, true);
  power.setMode(aquarium::PowerMode::ScreenOff);
  audio.stop();
  if (appliedBrightness > 0) fadeBacklight(appliedBrightness, 0, fadeMs);
  else Set_Backlight_Fine(0.0f);
  smoothBrightness = 0.0f;
  appliedBrightness = 0;
  appliedDuty10 = 0;
  waitLcdIdle();
  LCD_Sleep(true);
  enterSleepCpuClock();
}

static void wakeScreenCleanly(const char *reason, bool fromUsbStandby, uint32_t nowMs) {
  Serial.printf("aquarium screen ON (%s)\n", reason);
  flipSlept = false;
  criticalBatSinceMs = 0;
  touchWake.reset();
  motion.consumeDoubleKnock();
  motion.consumeGentleKnock();
  guide.cancel();
  dragGesture.cancel(scene);
  restoreActiveCpuClock();
  lastActivityMs = nowMs;
  waitLcdIdle();
  if (fromUsbStandby) power.wakeFromUsbStandby();
  else power.setMode(aquarium::PowerMode::Active);
  LCD_Sleep(false);
  // v28.1 Instant RTC clock/day-night/offline-eco sync + natural living catch-up BEFORE Frame 1 draws!
  const float awaySec = screenOffSinceMs ? float(nowMs - screenOffSinceMs) / 1000.0f : 0.0f;
  screenOffSinceMs = 0;
  updateDaylight(false);
  scene.prepareNaturalWake(awaySec);
  if (!guide.overlayOpen()) scene.greetOwnerOnWake();
  const auto pwr = power.status();
  scene.setPowerHint(pwr.percent, pwr.usbPowered, pwr.ecoMode);
  if (frame) {
    if (guide.opened()) aquarium::drawFishGuide(frame, guide.page(), scene.time, guide.position(), &scene, guide.previewReaction(), guide.selectedWonderSlot(), polaroidGalleryCount, guide.guideGridOpened(), guide.sceneryTab(), guide.previewYaw(), guide.previewPitch(), guide.previewSpinning());
    else if (guide.settingsOpened()) aquarium::drawSettingsMenu(frame, scene, pwr, guide.settingsTab(), editClockMin, guide.clearCacheStage(), guide.clearCacheTimeFrac(), guide.touchShutdownHold());
    else aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup());
    LCD_DrawLandscape(frame);
  }
  uint8_t wakeBright = scene.brightness();
  if (!scene.isNightlightMode() && scene.isAutoDimEnabled() && !scene.isCurtainActive() && rtcMinutes >= 0 &&
      (!hasManualBright || nowMs - lastManualBrightMs >= 1800000UL)) {
    wakeBright = aquarium::autoDimTargetBrightness(rtcMinutes, scene.dayBrightnessValue(), scene.nightBrightnessValue());
  }
  if (pwr.ecoMode && wakeBright > 50) wakeBright = 50;
  fadeBacklight(0, wakeBright, 320);
  audio.setMuted(scene.isMuted());
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
  audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  audio.resume(scene.isMuted());
  audio.setVolume(scene.volume());
  lastFrameUs = micros();
}

void loop() {
  feedWdt();
  const uint32_t nowMs = millis();
  const auto powerEvent = power.update(nowMs);
  if (powerEvent == aquarium::PowerEvent::RequestShutdown) {
    restoreActiveCpuClock();
    executeSafeShutdown("long_press");
    lastFrameUs = micros();
    return;
  }
  if (powerEvent == aquarium::PowerEvent::WakeFromStandby) {
    wakeScreenCleanly("USB standby wake", true, nowMs);
    return;
  }
  if (powerEvent == aquarium::PowerEvent::ToggleScreen) {
    lastActivityMs = nowMs;
    if (power.currentMode() == aquarium::PowerMode::Active) {
      enterScreenOffCleanly("short press", false, nowMs, 300);
    } else if (power.currentMode() == aquarium::PowerMode::ScreenOff) {
      wakeScreenCleanly("short press", false, nowMs);
      return;
    }
    lastFrameUs = micros();
    return;
  }

  // While screen is sleeping or in USB soft-off standby, idle cleanly at low CPU power.
  // If put to sleep via Flip-to-Sleep (face-down on desk), automatically wake smoothly when flipped upright!
  if (power.currentMode() == aquarium::PowerMode::UsbStandby ||
      power.currentMode() == aquarium::PowerMode::ScreenOff) {
    if (power.currentMode() == aquarium::PowerMode::ScreenOff) {
      pollBackgroundNetSync();
      // v28.2 Critical LiPo battery protection even while ScreenOff (silent save + power cut at <=5% for 10s)!
      static uint32_t lastSleepBatMs = 0;
      if (nowMs - lastSleepBatMs >= 500UL) {
        lastSleepBatMs = nowMs;
        const auto spwr = power.status();
        if (spwr.criticalBattery) {
          if (!criticalBatSinceMs) criticalBatSinceMs = nowMs;
          else if (nowMs - criticalBatSinceMs >= 10000UL) {
            executeSafeShutdown("critical_battery_sleep", true);
            criticalBatSinceMs = 0;
            return;
          }
        } else {
          criticalBatSinceMs = 0;
        }
      }
      // Gently monitor RTC for Bedside Sunrise Wake-Up Alarm even while ScreenOff!
      if (scene.isAlarmEnabled() && (nowMs - lastClockMs >= 5000)) {
        updateDaylight(false);
        scene.step(0.05f);
        if (scene.sunriseWakeNeeded()) {
          Serial.println("aquarium screen ON (bedside sunrise wake-up alarm!)");
          const float awaySec = screenOffSinceMs ? float(nowMs - screenOffSinceMs) / 1000.0f : 0.0f;
          screenOffSinceMs = 0;
          scene.prepareNaturalWake(awaySec);
          flipSlept = false;
          touchWake.reset();
          restoreActiveCpuClock();
          lastActivityMs = nowMs;
          waitLcdIdle();
          power.setMode(aquarium::PowerMode::Active);
          LCD_Sleep(false);
          appliedBrightness = 0;
          Set_Backlight(0);
          audio.resume(scene.isManualMuted());
          audio.setVolume(scene.isManualMuted() ? 0 : std::max<uint8_t>(scene.storedVolume(), 48));
          audio.setAmbientMode(scene.ambientMode());
          audio.setTheme(scene.theme());
          audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
          audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
          audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
          lastFrameUs = micros();
          return;
        }
      }
      if (imuReady && imu.sample(ax, ay, az)) {
        ++imuSamples;
        motion.update(ax, ay, az, 0.025f);
        motion.consumeGentleKnock();
        motion.consumeSnowglobe();
        const bool flipWakeNow = flipSlept && !motion.faceDownSleeping();
        const bool knockWakeNow = !motion.faceDownSleeping() &&
                                  (nowMs - screenOffSinceMs >= 1200UL) &&
                                  motion.consumeDoubleKnock();
        if (flipWakeNow || knockWakeNow) {
          wakeScreenCleanly(flipWakeNow ? "flip wake" : "double-knock wake", false, nowMs);
          return;
        }
      }
      // v28.4 Low-power INT-driven Finger Double-Tap-to-Wake (idle fallback 250ms cuts I2C wakeups 80%; 40ms once Tap 1 lands!)
      static uint32_t lastSleepTouchMs = 0;
      const bool sleepArmed = (nowMs - screenOffSinceMs >= 1200UL);
      const uint32_t touchCadenceMs = touchWake.waitingSecondTap(nowMs) ? 40UL : 250UL;
      if (touchReady && sleepArmed && !motion.faceDownSleeping() &&
          (digitalRead(CST3530_INT_PIN) == LOW || (nowMs - lastSleepTouchMs >= touchCadenceMs))) {
        lastSleepTouchMs = nowMs;
        if (Touch2_Read_Data()) {
          uint16_t rx = 0, ry = 0;
          uint8_t pts = 0;
          const bool down = Touch2_Get_XY(&rx, &ry, nullptr, &pts, 1) && pts > 0;
          aquarium::TouchPoint loc{};
          const bool validLoc = down && aquarium::landscapeTouch(rx, ry, loc);
          if (touchWake.update(validLoc, loc.x, loc.y, nowMs, sleepArmed, motion.faceDownSleeping())) {
            wakeScreenCleanly("touch double-tap wake", false, nowMs);
            return;
          }
        }
      }
      // v29.0 Pure-Battery ESP32-S3 Hardware Light Sleep (strictly NEVER on USB/JTAG; keeps BAT_Control GPIO7 hardware-latched!)
      const auto lpwr = power.status();
      const uint32_t offElapsedMs = screenOffSinceMs ? (nowMs - screenOffSinceMs) : 0UL;
      const bool pinsIdle = (digitalRead(aquarium::power_hw::PinKeyBat) == HIGH) &&
                            (!touchReady || motion.faceDownSleeping() || digitalRead(CST3530_INT_PIN) == HIGH);
      if (aquarium::shouldEnterPureBatteryLightSleep(
              true, lpwr.usbPowered, usb_serial_jtag_is_connected(),
              lpwr.criticalBattery, bgNetSyncRunning || pendingNetSync,
              offElapsedMs,
              !pinsIdle || nowMs < lightSleepDeferUntilMs || touchWake.waitingSecondTap(nowMs))) {
        feedWdt();
        const gpio_num_t latchPin = static_cast<gpio_num_t>(aquarium::power_hw::PinBatControl);
        gpio_hold_en(latchPin);
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
        esp_sleep_enable_timer_wakeup(8000000ULL); // 8s (< 15s WDT) for alarm & critical-battery checks
        gpio_wakeup_enable(static_cast<gpio_num_t>(aquarium::power_hw::PinKeyBat), GPIO_INTR_LOW_LEVEL);
        if (touchReady && !motion.faceDownSleeping()) {
          gpio_wakeup_enable(static_cast<gpio_num_t>(CST3530_INT_PIN), GPIO_INTR_LOW_LEVEL);
        }
        esp_sleep_enable_gpio_wakeup();
        esp_light_sleep_start();
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
        gpio_hold_dis(latchPin);
        feedWdt();
        if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO) {
          // Defer re-entering Light Sleep for 8s so Key_BAT debounce & finger double-tap-to-wake run at full speed!
          lightSleepDeferUntilMs = millis() + 8000UL;
        }
        power.sampleBatteryNow();
        return;
      }
    }
    pollImuCalibration();
    saveProgressIfDue(nowMs);
    delay(25);
    return;
  }

  // Optional auto screen-off sleep timer (5 / 15 / 30 min) with gentle 45s bedtime fade-out!
  if (scene.sunriseWakeNeeded()) lastActivityMs = nowMs;
  const uint32_t autoSleepMs = uint32_t(scene.autoSleepMinutes()) * 60000UL;
  const uint32_t idleElapsedMs = nowMs - lastActivityMs;
  if (autoSleepMs > 0 && idleElapsedMs >= autoSleepMs) {
    enterScreenOffCleanly("auto idle sleep", false, nowMs, 260);
    return;
  }

  // Auto-protect LiPo battery if voltage stays critically low (<=5%) on pure battery for 10s,
  // and enable hysteresis smart Eco Power-Saver (<=28% enter, >=33% or USB exit!).
  const auto pwr = power.status();
  const bool lowBatEco = pwr.ecoMode;
  scene.setPowerHint(pwr.percent, pwr.usbPowered, lowBatEco);
  if (pwr.criticalBattery) {
    if (!criticalBatSinceMs) criticalBatSinceMs = nowMs;
    else if (nowMs - criticalBatSinceMs >= 10000) {
      executeSafeShutdown("critical_battery");
      criticalBatSinceMs = 0;
      return;
    }
  } else {
    criticalBatSinceMs = 0;
  }

  reportRuntime(nowMs);
  if (!frame) {
    delay(100);
    return;
  }

  static uint32_t lastTouch = 0;
  const uint32_t now = micros();
  const bool batteryEcoIdle = !pwr.usbPowered && !guide.overlayOpen() &&
                              scene.activeWonder() == aquarium::WonderType::None &&
                              (nowMs - lastActivityMs >= 120000UL);
  const uint32_t targetInterval = batteryEcoIdle ? EcoFrameIntervalUs : FrameIntervalUs;
  if (now - lastTouch >= (guide.overlayOpen() ? 13000u : 22000u)) {
    lastTouch = now;
    pollTouch();
  }
  const uint32_t elapsed = now - lastFrameUs;
  if (elapsed < targetInterval) {
    delay(1);
    return;
  }
  lastFrameUs = now;
  if (nowMs - lastClockMs >= 15000) updateDaylight(false);
  saveProgressIfDue(nowMs);
  const uint32_t renderStart = micros();
  const float dt = elapsed / 1000000.0f;
  if (imuReady) {
    if (imu.sample6(ax, ay, az, gx, gy, gz)) {
      imuConsecFails = 0;
      ++imuSamples;
    } else {
      if (++imuConsecFails >= 45) {
        // v21.0 Automatic I2C bus recovery if a rare ESD glitch ever stalls QMI8658C/RTC I2C!
        Wire.end();
        delay(4);
        Wire.begin(11, 10, 400000);
        Wire.setTimeOut(10);
        imuReady = imu.begin();
        imuConsecFails = 0;
        Serial.printf("aquarium i2c bus auto-recovered imu=%d\n", imuReady ? 1 : 0);
      }
      ax = ay = az = gx = gy = gz = 0.0f;
    }
  }
  if (imuReady && imuConsecFails == 0) {
    if (motion.update(ax, ay, az, dt)) {
      scene.shake();
      ++shakeEvents;
      lastActivityMs = nowMs;
    }
    motion.updateGyro(gx, gy, gz, dt);
    if (motion.faceDownSleeping()) {
      if (scene.isAlarmRinging()) {
        scene.dismissAlarm();
        Serial.println("aquarium sunrise alarm dismissed by flip");
      }
      enterScreenOffCleanly("flip face-down", true, nowMs, 260);
      return;
    }
    const int8_t wristFlick = motion.consumeWristFlick();
    if (wristFlick != 0) {
      if (guide.opened() && !guide.guideGridOpened()) {
        if (guide.wristFlipGuide(wristFlick)) {
          lastActivityMs = nowMs;
          if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
          Serial.printf("aquarium gyro wrist-flick guide dir=%d page=%u\n", int(wristFlick), guide.page());
        }
      } else if (guide.albumOpened() && !guide.albumSlideshow() && polaroidGalleryCount > 1) {
        if (fadeFrame) {
          const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
          memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
          uiFadeStep = 1;
        }
        albumIdx = uint8_t((albumIdx + polaroidGalleryCount + (wristFlick > 0 ? 1 : -1)) % polaroidGalleryCount);
        lastActivityMs = nowMs;
        if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
        Serial.printf("aquarium gyro wrist-flick album dir=%d idx=%u\n", int(wristFlick), unsigned(albumIdx));
      }
    }
    if (!guide.overlayOpen()) {
      if (motion.consumeSnowglobe()) {
        scene.triggerSnowglobe();
        lastActivityMs = nowMs;
      } else if (motion.consumeDoubleKnock()) {
        if (scene.isAlarmRinging()) {
          scene.dismissAlarm();
          Serial.println("aquarium sunrise alarm dismissed by double knock");
        } else {
          scene.onDeskKnock();
        }
        lastActivityMs = nowMs;
      } else if (motion.consumeGentleKnock()) {
        if (scene.isAlarmRinging()) {
          scene.dismissAlarm();
          Serial.println("aquarium sunrise alarm dismissed by gentle knock");
        } else {
          scene.gentleGlassKnock();
        }
        lastActivityMs = nowMs;
      }
    } else {
      motion.consumeSnowglobe();
      motion.consumeDoubleKnock();
      motion.consumeGentleKnock();
    }
    if (fabsf(motion.tiltX()) > 0.16f || fabsf(motion.tiltY()) > 0.16f) lastActivityMs = nowMs;
    scene.setTilt(motion.tiltX(), motion.tiltY());
    scene.setGyroSlosh(motion.gyroSloshX(), motion.gyroSloshY());
  } else {
    scene.setTilt(0, 0);
    scene.setGyroSlosh(0, 0);
  }
  pollBackgroundNetSync();
  pollImuCalibration();
  // Non-blocking background Wi-Fi auto-sync on Core 0 after smooth boot fade-in completes,
  // plus one gentle 45s cold-boot retry if RTC is still uncalibrated and silent hourly weather/RTC refresh!
  if (!bootAutoSyncDone && !bootFadeActive && totalFrames >= 12) {
    bootAutoSyncDone = true;
    if (!lowBatEco && wifiSsid[0] && (rtcMinutes < 0 || !scene.hasRealTemp())) {
      startBackgroundNetSync(5500);
    }
  } else if (!bootRetrySyncDone && bootAutoSyncDone && rtcMinutes < 0 && nowMs >= 45000UL &&
             !lowBatEco && wifiSsid[0] && !bgNetSyncRunning && !pendingNetSync && !pendingWifiPortal &&
             !guide.overlayOpen() && !dragGesture.captured()) {
    bootRetrySyncDone = true;
    startBackgroundNetSync(5500);
  } else if (!lowBatEco && wifiSsid[0] && !bgNetSyncRunning && !pendingNetSync && !pendingWifiPortal &&
             !guide.overlayOpen() && !dragGesture.captured() &&
             (!scene.pomodoroActive() || scene.pomodoroRemainingSec() > 90) &&
             (nowMs - lastNetSyncMs >= 3600000UL)) {
    startBackgroundNetSync(7000);
  }
  if (pendingTouchShutdown) {
    pendingTouchShutdown = false;
    pendingTouchSleep = false;
    guide.close();
    restoreActiveCpuClock();
    executeSafeShutdown("touch_long_press");
    lastFrameUs = micros();
    return;
  }
  if (pendingTouchSleep) {
    pendingTouchSleep = false;
    if (power.currentMode() == aquarium::PowerMode::Active) {
      enterScreenOffCleanly("touch sleep", false, nowMs, 300);
      lastFrameUs = micros();
      return;
    }
  }
  if (pendingWifiPortal) {
    performWifiPortal();
    return;
  }
  if (pendingPhoneStudio) {
    performPhoneStudio();
    return;
  }
  if (pendingNetSync) {
    performNetworkSync();
    return;
  }
  guide.step(dt);
  if (!guide.overlayOpen() && (guide.pinchChargeProgress() > 0.08f || guide.pinchSprinkling())) {
    const auto tp = guide.touchPosition();
    scene.anticipateFeed(tp.x, tp.y);
  }
  scene.step(dt);
  const float bedtimeFade = scene.sunriseWakeNeeded() ? 1.0f : aquarium::bedtimeFadeFactor(nowMs - lastActivityMs, autoSleepMs);
  if (scene.isAlarmRinging()) {
    const bool alarmMute = scene.isManualMuted();
    const uint8_t alarmVol = std::max<uint8_t>(scene.storedVolume(), 48);
    audio.setMuted(alarmMute);
    audio.setVolume(alarmMute ? 0 : alarmVol);
    if (audioPackReadyFlag && !jukeAlarmLoaded) loadAlarmTrackNow();
  } else {
    if (jukeAlarmLoaded) {
      jukeAlarmLoaded = false;
      audio.setJukeboxForced(false);
      audio.stopJukeboxClip();
      jukeLoaded = false;
    }
    const uint8_t effectiveVol = static_cast<uint8_t>(float(scene.volume()) * bedtimeFade + 0.5f);
    audio.setMuted(scene.isMuted() || bedtimeFade <= 0.005f);
    audio.setVolume(effectiveVol);
    if (scene.ambientMode() == aquarium::AmbientMode::Jukebox && audioPackReadyFlag) {
      if (!jukeLoaded) {
        loadJukeboxTrackNow(jukeTrackIdx);
      } else if (audio.consumeJukeboxCycleEnded()) {
        if (jukeIsCustom) {
          const uint8_t nxt = audioStore.nextCustomBgmTrackIndex(jukeTrackIdx);
          if (nxt != jukeTrackIdx) loadJukeboxTrackNow(nxt, true);
        } else {
          jukeTrackIdx = uint8_t((jukeTrackIdx + 1u) % 3u);
          loadJukeboxTrackNow(jukeTrackIdx);
        }
      }
    }
  }
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
  audio.setRainLevel(scene.rainAudioLevel());
  audio.setWhalePresence(scene.whaleAudioPresence());
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  for (;;) {
    aquarium::SoundEvent ev = aquarium::SoundEvent::None;
    float pan = 0.0f;
    if (!scene.popSoundEventEx(ev, pan)) break;
    audio.play(ev, pan);
  }
  {
    const int8_t ffx = scene.popPendingFfatSfx();
    if (ffx >= 0 && audioPackReadyFlag && !scene.isMuted() && scene.volume() > 0) {
      playFfatSfxNow(uint8_t(ffx));
    }
  }
  uint8_t baseBrightness = scene.brightness();
  if (!scene.isNightlightMode() && scene.isAutoDimEnabled() && !scene.isCurtainActive() && rtcMinutes >= 0 && !scene.sunriseWakeNeeded() &&
      (!hasManualBright || nowMs - lastManualBrightMs >= 1800000UL)) {
    uint8_t dimB = aquarium::autoDimTargetBrightness(rtcMinutes, scene.dayBrightnessValue(), scene.nightBrightnessValue());
    if (lowBatEco && dimB > 50) dimB = 50;
    baseBrightness = dimB;
  }
  uint8_t targetBrightness = static_cast<uint8_t>(float(baseBrightness) * bedtimeFade + 0.5f);
  if (scene.sunriseWakeNeeded()) {
    const uint8_t sunB = static_cast<uint8_t>(float(scene.dayBrightnessValue()) * scene.sunriseProgress() + 0.5f);
    targetBrightness = std::max<uint8_t>(8, sunB);
  }
  if (bootFadeActive) {
    const uint32_t fadeElapsed = nowMs - bootFadeStartMs;
    constexpr uint32_t BootFadeMs = 320;
    if (fadeElapsed >= BootFadeMs) {
      bootFadeActive = false;
      if (!bootGreeted) {
        bootGreeted = true;
        if (!guide.overlayOpen()) scene.greetOwnerOnWake();
      }
    } else {
      const float t = float(fadeElapsed) / float(BootFadeMs);
      const float eased = 0.5f - 0.5f * cosf(t * 3.1415926f);
      const float blended = float(bootFadeStartBrightness) +
                            (float(targetBrightness) - float(bootFadeStartBrightness)) * eased;
      targetBrightness = static_cast<uint8_t>(std::max(0.0f, std::min(100.0f, blended + 0.5f)));
    }
  }
  if (bootFadeActive || brightnessSlidingNow) {
    smoothBrightness = float(targetBrightness);
  } else {
    smoothBrightness = aquarium::slewBacklightPercent(smoothBrightness, float(targetBrightness), dt);
  }
  brightnessSlidingNow = false;
  const uint16_t targetDuty10 = aquarium::perceptualBacklightDuty10Bit(smoothBrightness);
  if (targetDuty10 != appliedDuty10) {
    Set_Backlight_Fine(smoothBrightness);
    appliedDuty10 = targetDuty10;
  }
  appliedBrightness = static_cast<uint8_t>(smoothBrightness + 0.5f);
  if (scene.meals != recordedMeals) {
    recordedMeals = scene.meals;
    progressDirty = true;
    scene.statsDirty = true;
  }
  // Desk Polaroid Slideshow auto-advance every 15s with silky 6-frame cross-fade!
  if (guide.albumSlideshow() && polaroidGalleryCount > 1 && nowMs - albumSlideLastMs >= 15000UL) {
    albumSlideLastMs = nowMs;
    albumIdx = uint8_t((albumIdx + 1) % polaroidGalleryCount);
    if (fadeFrame) {
      const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
      memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
      uiFadeStep = 1;
    }
  }
  // v12.0 USB plug-in charging sparkle celebration & unplug estimated-runtime toast!
  const int8_t curUsb = pwr.usbPowered ? 1 : 0;
  if (totalFrames >= 15) {
    if (lastUsbPowerState >= 0 && curUsb != lastUsbPowerState) {
      const uint16_t estMin = (!pwr.usbPowered && pwr.percent > 0)
          ? aquarium::estimateBatteryMinutes(pwr.percent, float(scene.brightness()), lowBatEco, scene.isNightlightMode()) : 0;
      scene.onUsbPowerChanged(pwr.usbPowered, estMin);
      Serial.printf("aquarium usb_power_changed usb=%d est_min=%u\n", int(curUsb), unsigned(estMin));
    }
    lastUsbPowerState = curUsb;
  }
  // Silky 6-frame (~0.19s) SWAR cross-fade transition whenever opening/closing Album/Guide/Grid/Settings/Diagnostics or switching Theme!
  const uint8_t uiModeCode = guide.diagnosticsOpened() ? 4u
                           : guide.albumSlideshow() ? 5u
                           : guide.albumOpened() ? 3u
                           : guide.guideGridOpened() ? 6u
                           : guide.opened() ? 1u
                           : guide.settingsOpened() ? 2u : 0u;
  const uint8_t curScreenKey = static_cast<uint8_t>(uiModeCode | (static_cast<uint8_t>(scene.theme()) << 3));
  if (totalFrames > 2 && curScreenKey != lastUiScreenKey && fadeFrame) {
    const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
    memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
    uiFadeStep = 1;
  }
  lastUiScreenKey = curScreenKey;
  // v11.0 1-second rolling FPS sparkline ring buffer & polite critical low-battery audio cue (<=12% pure battery!)
  ++fpsHistFrames;
  if (lastFpsHistMs == 0) lastFpsHistMs = nowMs;
  if (nowMs - lastFpsHistMs >= 1000UL) {
    const float instFps = float(fpsHistFrames * 1000.0) / float(nowMs - lastFpsHistMs);
    const int q = int(instFps * 2.0f + 0.5f);
    fpsHistBuf[fpsHistHead] = static_cast<uint8_t>(q < 0 ? 0 : (q > 120 ? 120 : q));
    fpsHistHead = static_cast<uint8_t>((fpsHistHead + 1u) % aquarium::HardwareDiagView::FpsHistCap);
    if (fpsHistCount < aquarium::HardwareDiagView::FpsHistCap) ++fpsHistCount;
    fpsHistFrames = 0;
    lastFpsHistMs = nowMs;
  }
  if (!pwr.usbPowered && pwr.batteryPresent && pwr.percent >= 0 && pwr.percent <= 12 &&
      !scene.isMuted() && scene.volume() > 0 &&
      (!hasCritBatCue || nowMs - lastCritBatCueMs >= 180000UL)) {
    lastCritBatCueMs = nowMs;
    hasCritBatCue = true;
    audio.play(aquarium::SoundEvent::HydrateCue, 0.0f);
    Serial.printf("aquarium critical battery gentle cue pct=%d vbat=%.2fV\n", int(pwr.percent), pwr.voltage);
  }
  if (guide.diagnosticsOpened()) {
    aquarium::HardwareDiagView dv{};
    const uint32_t diffMs = nowMs - lastReportMs;
    const uint32_t winMs = diffMs > 0 ? diffMs : 1u;
    dv.fps = diagFps > 0.1f ? diagFps : (sampleFrames > 0 ? float(sampleFrames * 1000.0 / winMs) : 0.0f);
    dv.renderMs = diagRenderMs > 0 ? diagRenderMs
                : static_cast<uint16_t>((sampleFrames ? renderTotalUs / sampleFrames : 0) / 1000u);
    dv.spiMs = diagSpiMs > 0 ? diagSpiMs : static_cast<uint16_t>(lastLcdPushUs / 1000u);
    dv.freeHeapKb = ESP.getFreeHeap() / 1024u;
    dv.freePsramKb = ESP.getFreePsram() / 1024u;
    dv.albumCount = polaroidGalleryCount;
    dv.ffatReady = polaroidStore.isReady();
    dv.ffatUsedKb = static_cast<uint16_t>(std::min<uint32_t>(65535u, audioStore.usedKb()));
    dv.ffatTotalKb = static_cast<uint16_t>(std::min<uint32_t>(65535u, audioStore.totalKb()));
    dv.audioPackReady = audioPackReadyFlag;
    dv.customAudioCount = audioStore.totalCustomCount();
    dv.vbat = pwr.voltage;
    dv.batPct = pwr.percent;
    dv.usbPowered = pwr.usbPowered;
    dv.ecoMode = lowBatEco;
    dv.estMinutes = (!pwr.usbPowered && pwr.percent > 0)
        ? aquarium::estimateBatteryMinutes(pwr.percent, float(scene.brightness()), lowBatEco, scene.isNightlightMode()) : 0;
    dv.tiltX = motion.tiltX();
    dv.tiltY = motion.tiltY();
    dv.touchOk = touchReady;
    strncpy(dv.wifiSsid, wifiSsid, sizeof(dv.wifiSsid) - 1);
    dv.wifiSsid[sizeof(dv.wifiSsid) - 1] = '\0';
    memcpy(dv.fpsHist, fpsHistBuf, sizeof(dv.fpsHist));
    dv.fpsHistCount = fpsHistCount;
    dv.fpsHistHead = fpsHistHead;
    aquarium::drawDiagnosticsCard(frame, dv, scene.time);
  } else if (guide.albumOpened()) {
    aquarium::PolaroidAlbumView av{};
    av.count = polaroidGalleryCount;
    if (polaroidGalleryCount > 0) {
      if (albumIdx >= polaroidGalleryCount) albumIdx = 0;
      av.index = albumIdx;
      av.pixels = getPolaroidSlot(albumIdx);
      av.meta = getPolaroidMeta(albumIdx);
    }
    av.confirmDelete = guide.albumDeleteArmed();
    av.slideshow = guide.albumSlideshow();
    av.clockMinutes = rtcMinutes;
    aquarium::drawPolaroidAlbum(frame, av, scene.time);
  } else if (guide.opened()) {
    aquarium::drawFishGuide(frame, guide.page(), scene.time, guide.position(), &scene, guide.previewReaction(), guide.selectedWonderSlot(), polaroidGalleryCount, guide.guideGridOpened(), guide.sceneryTab(), guide.previewYaw(), guide.previewPitch(), guide.previewSpinning());
  } else if (guide.settingsOpened()) {
    aquarium::drawSettingsMenu(frame, scene, pwr, guide.settingsTab(), editClockMin, guide.clearCacheStage(), guide.clearCacheTimeFrac(), guide.touchShutdownHold());
  } else {
    const auto tp = guide.touchPosition();
    aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup(), guide.pressedButton(),
                           guide.pinchChargeProgress(), tp.x, tp.y, guide.pinchSprinkling(), guide.popupEase());
    // Auto-save crisp Polaroid snapshot right after shutter flash settles into 6-photo PSRAM + persistent FFat album!
    if (polaroidGallery[0]) {
      if (scene.polaroidSnapReady() && !polaroidSnapCapturedThisShot) {
        savePolaroidSnapshot(frame, true);
        polaroidSnapCapturedThisShot = true;
      } else if (!scene.polaroidFrameActive()) {
        polaroidSnapCapturedThisShot = false;
      }
    }
  }
  if (uiFadeStep > 0 && fadeFrame) {
    constexpr uint8_t FadeFrames = 6;
    const unsigned a = (unsigned(uiFadeStep) * 16u) / (FadeFrames + 1u);
    const unsigned inv = 16u - a;
    for (int i = 0; i < aquarium::W * aquarium::H; ++i) {
      const uint32_t s = (uint32_t(frame[i]) | (uint32_t(frame[i]) << 16)) & 0x07E0F81Fu;
      const uint32_t d = (uint32_t(fadeFrame[i]) | (uint32_t(fadeFrame[i]) << 16)) & 0x07E0F81Fu;
      const uint32_t r = ((s * a + d * inv + 0x01004008u) >> 4) & 0x07E0F81Fu;
      frame[i] = uint16_t(r | (r >> 16));
    }
    if (++uiFadeStep > FadeFrames) uiFadeStep = 0;
  }
  const uint32_t renderEnd = micros();
  const uint32_t syncUs = submitFrameAsync();
  const uint32_t end = micros();
  renderTotalUs += renderEnd - renderStart;
  transferTotalUs += syncUs;
  const uint32_t workMs = (end - now) / 1000;
  ++workHistogram[workMs < 100 ? workMs : 100];
  ++totalFrames;
  ++sampleFrames;
  // Adaptive Eco-FPS pacing + v22.0 Pure-Battery Smart CPU Scaling (80 / 160 / 240 MHz)!
  const bool recentAct = (nowMs - lastActivityMs < 4500UL) || dragGesture.captured() || uiFadeStep > 0;
  const bool netBusy = bgNetSyncRunning || pendingNetSync || pendingWifiPortal || pendingPhoneStudio;
  const uint32_t wantCpuMhz = aquarium::recommendedActiveCpuMhz(
      pwr.usbPowered, scene.isNightlightMode(), scene.pureView() == aquarium::PureViewMode::BigClock,
      lowBatEco, recentAct, guide.overlayOpen(), netBusy);
  setActiveCpuClockMhz(wantCpuMhz);
  const uint16_t paceMs = aquarium::adaptiveFrameIntervalMs(pwr.usbPowered, lowBatEco, recentAct, scene.isNightlightMode());
  if (paceMs > 0 && workMs + 2 < paceMs) {
    vTaskDelay(pdMS_TO_TICKS(paceMs - workMs));
  }
}
