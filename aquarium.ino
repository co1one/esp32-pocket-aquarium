#include <Arduino.h>
#include <new>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <soc/rtc_cntl_reg.h>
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
static uint32_t bootReadyMs = 0;
static bool otaConfirmPending = false;

struct BootTraceRecord {
  uint32_t magic;
  uint32_t bootSeq;
  uint32_t setupMs;
  uint32_t lcdDoneMs;
  uint32_t blDoneMs;
  uint32_t offMs;
  uint32_t wakeMs;
  uint16_t vbatMv;
  uint8_t resetReason;
  uint8_t flags;          // bit0=keyBoot, bit1=usb, bit2=blOk, bit3=frameOk, bit4=touchOk, bit5=imuOk
  uint8_t bootBl;
  uint8_t offReasonCode;  // 0=none, 1=short_press, 2=flip, 3=auto_idle, 4=touch_sleep, 5=shutdown
  uint8_t wakeReasonCode; // 0=none, 1=short_press, 2=usb_standby, 3=flip, 4=knock, 5=touch, 6=alarm
  uint8_t pad;
};
static constexpr uint32_t BootTraceMagic = 0x42545231u; // "BTR1"
static BootTraceRecord prevBootTrace{};
static BootTraceRecord curBootTrace{};
static bool hasPrevBootTrace = false;

static void printBootTraceLine(const char *tag, const BootTraceRecord &tr) {
  Serial.printf(
      "aquarium %s seq=%lu reset=%u key=%u usb=%u vbat=%umV setup=%lums lcd=%lums bl=%lums bl_ok=%u f_ok=%u t_ok=%u i_ok=%u bbl=%u off=%lums(r=%u) wake=%lums(r=%u)\n",
      tag, (unsigned long)tr.bootSeq, unsigned(tr.resetReason),
      unsigned(tr.flags & 1u), unsigned((tr.flags >> 1) & 1u), unsigned(tr.vbatMv),
      (unsigned long)tr.setupMs, (unsigned long)tr.lcdDoneMs, (unsigned long)tr.blDoneMs,
      unsigned((tr.flags >> 2) & 1u), unsigned((tr.flags >> 3) & 1u),
      unsigned((tr.flags >> 4) & 1u), unsigned((tr.flags >> 5) & 1u), unsigned(tr.bootBl),
      (unsigned long)tr.offMs, unsigned(tr.offReasonCode),
      (unsigned long)tr.wakeMs, unsigned(tr.wakeReasonCode));
}

static uint8_t encodeScreenOffReason(const char *reason) {
  if (!reason) return 0u;
  if (strstr(reason, "short")) return 1u;
  if (strstr(reason, "flip")) return 2u;
  if (strstr(reason, "idle")) return 3u;
  if (strstr(reason, "touch")) return 4u;
  return 5u;
}

static uint8_t encodeWakeReason(const char *reason, bool fromUsbStandby) {
  if (fromUsbStandby) return 2u;
  if (!reason) return 0u;
  if (strstr(reason, "short")) return 1u;
  if (strstr(reason, "flip")) return 3u;
  if (strstr(reason, "knock")) return 4u;
  if (strstr(reason, "touch")) return 5u;
  if (strstr(reason, "alarm")) return 6u;
  return 1u;
}
static uint8_t lastVolCueStep = 255;
static uint32_t lastVolCueMs = 0;
static bool progressDirty;
static uint32_t recordedMeals;
static uint32_t lastSaveMs;
static uint16_t *frame;
static uint16_t *presentFrame;
static uint16_t *fadeFrame;
static uint8_t uiFadeStep = 0; // 0=idle, 1..4 = silky 0.13s cross-fade between Guide/Settings/Themes!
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
static bool polaroidSlotLoaded[PolaroidGalleryCap]{};
static uint8_t polaroidDiskIdx[PolaroidGalleryCap]{};
static SemaphoreHandle_t polaroidMutex = nullptr;
static volatile bool polaroidBgLoading = false;
static uint8_t polaroidGalleryCount = 0;
static uint8_t polaroidGalleryHead = 0;
static uint16_t polaroidTotalShots = 0;
static uint8_t albumIdx = 0;
static bool polaroidSnapCapturedThisShot = false;
static uint32_t lastManualBrightMs = 0;
static bool hasManualBright = false;
static uint16_t *bgCache;
static uint32_t *propSpriteBuf;
static uint32_t *hotPropSramBuf;
static int16_t *fish3dZBufSram;

namespace aquarium { namespace fish3d { void setExternalZBuf(int16_t *buf); } }

static constexpr size_t Fish3DZBufPixels = 104u * 84u;  // 17.1 KB zero-wait Internal SRAM Micro Z-Buffer for all 22 3D species!

static void allocHotSramCaches() {
  // v42.5: All 22 species render via true 3D + PSRAM BodySkinCache + SRAM MicroZBuf;
  // hot props (cave/grass/waterweed/clam) use zero-DRAM PSRAM PreLitPropCache!
  scene.setActiveFishSramCache(nullptr, 0);
  scene.setHotPropSramCache(nullptr, 0);
  if (!fish3dZBufSram) {
    fish3dZBufSram = static_cast<int16_t *>(heap_caps_malloc(
        Fish3DZBufPixels * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    aquarium::fish3d::setExternalZBuf(fish3dZBufSram);
  }
}

static bool profNextFrame = false;
static uint32_t profImuUs = 0, profStepUs = 0, profAudioUs = 0, profDrawUs = 0, profSyncUs = 0;

static void releaseHotSramCaches(bool keepFishZBuf = false) {
  scene.setActiveFishSramCache(nullptr, 0);
  scene.setHotPropSramCache(nullptr, 0);
  if (hotPropSramBuf) { heap_caps_free(hotPropSramBuf); hotPropSramBuf = nullptr; }
  if (!keepFishZBuf) {
    aquarium::fish3d::setExternalZBuf(nullptr);
    if (fish3dZBufSram) { heap_caps_free(fish3dZBufSram); fish3dZBufSram = nullptr; }
  }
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
static bool bootSyncSucceededTime = false;
static bool pendingWakeNetSync = false;
static uint32_t lastNetSyncMs = 0;
static int32_t savedTzOffsetSec = 8 * 3600;
static bool sysClockValid = false;
static int64_t sysLocalEpochBase = 0;
static uint32_t sysLocalEpochMs = 0;
static bool bootFadeActive = false;
static uint32_t bootFadeStartMs = 0;
static uint8_t bootFadeStartBrightness = 0;
static volatile bool bgNetSyncRunning = false;
static volatile bool bgNetSyncDone = false;
static volatile bool bgNetSyncCancel = false;
static bool bgNetUsedBackup = false;
static aquarium::NetSyncResult bgNetSyncResult{};
static char bgNetSsid[40]{};
static char bgNetPass[68]{};
static char bgNetSsid2[40]{};
static char bgNetPass2[68]{};
static uint32_t bgNetTimeoutMs = 9500;
static volatile UBaseType_t bgNetMinStack = 0;
static bool writeRtcDateTime(uint16_t year, uint8_t month, uint8_t day,
                             uint8_t hour, uint8_t minute, uint8_t second = 0);
static void setSysClockAnchor(uint16_t year, uint8_t month, uint8_t day,
                              uint8_t hour, uint8_t minute, uint8_t second) {
  if (!aquarium::isValidCivilDate(year, month, day) || hour > 23 || minute > 59 || second > 59) return;
  const int64_t ep = aquarium::unixEpochFromCivil(year, month, day, hour, minute, second);
  if (ep >= aquarium::MinValidUnixEpoch) {
    sysLocalEpochBase = ep;
    sysLocalEpochMs = millis();
    sysClockValid = true;
  }
}
static bool wdtActive = false;
static uint8_t imuConsecFails = 0;
static bool guidePageDirty = false;
static uint8_t savedGuidePage = 0;
static uint32_t settingsNvsMask = 0;
static uint32_t settingsDirtySinceMs = 0;
static uint8_t prevUnlockedHidden = 0;
static int8_t pendingDiscoverySpecies = -1;
static uint32_t lastSleepImuMs = 0;
static float smoothTiltX = 0.0f;
static float smoothTiltY = 0.0f;
static constexpr uint32_t SetBitBright    = 1u << 0;
static constexpr uint32_t SetBitVolMute   = 1u << 1;
static constexpr uint32_t SetBitQuiet     = 1u << 2;
static constexpr uint32_t SetBitAmbPreset = 1u << 3;
static constexpr uint32_t SetBitPureView  = 1u << 4;
static constexpr uint32_t SetBitClockSty  = 1u << 5;
static constexpr uint32_t SetBitGlassMist = 1u << 6;
static constexpr uint32_t SetBitHydrate   = 1u << 7;
static constexpr uint32_t SetBitAutoDim   = 1u << 8;
static constexpr uint32_t SetBitAlarm     = 1u << 9;
static constexpr uint32_t SetBitAutoDay   = 1u << 10;
static constexpr uint32_t SetBitShowClock = 1u << 11;
static constexpr uint32_t SetBitHrChime   = 1u << 12;
static constexpr uint32_t SetBitAutoSleep = 1u << 13;
static constexpr uint32_t SetBitTheme     = 1u << 14;
static constexpr uint32_t SetBitAirMode   = 1u << 15;
static constexpr uint32_t SetBitWxMode    = 1u << 16;
static inline void markSettingsNvsDirty(uint32_t bits, uint32_t nowMs) {
  settingsNvsMask |= bits;
  settingsDirtySinceMs = nowMs;
}
static inline void feedWdt() {
  if (wdtActive) esp_task_wdt_reset();
}
static void flushSettingsNvsIfDue(uint32_t nowMs, bool force = false);
static void saveHatsNow();
static void saveBottleNotesNow();
static void saveFishNicknamesNow();
static uint32_t lastReportMs;
static uint32_t totalFrames;
static uint32_t sampleFrames;
static uint32_t renderTotalUs;
static uint32_t transferTotalUs;
static float diagFps = 0.0f;
static uint16_t diagRenderMs = 0;
static uint16_t diagSpiMs = 0;
static uint16_t diagStepTenths = 0;
static uint16_t diagSeabedTenths = 0;
static uint16_t diagFishTenths = 0;
static bool silentDiagProf = false;
static uint8_t fpsHistBuf[aquarium::HardwareDiagView::FpsHistCap]{};
static uint8_t fpsHistCount = 0;
static uint8_t fpsHistHead = 0;
static uint32_t lastFpsHistMs = 0;
static uint16_t fpsHistFrames = 0;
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
static bool ensurePolaroidSlotLoaded(int physIdx) {
  if (physIdx < 0 || physIdx >= PolaroidGalleryCap || !polaroidGallery[physIdx]) return false;
  if (polaroidSlotLoaded[physIdx]) return true;
  if (!polaroidStore.isReady() || !polaroidMetas[physIdx].valid) return false;
  if (polaroidMutex && xSemaphoreTake(polaroidMutex, pdMS_TO_TICKS(1500)) == pdTRUE) {
    if (!polaroidSlotLoaded[physIdx]) {
      const bool ok = polaroidStore.loadSingleSlot(polaroidDiskIdx[physIdx], polaroidGallery[physIdx]);
      if (ok) polaroidSlotLoaded[physIdx] = true;
    }
    xSemaphoreGive(polaroidMutex);
  }
  return polaroidSlotLoaded[physIdx];
}
static void ensureAllPolaroidsLoaded() {
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (polaroidMetas[i].valid && !polaroidSlotLoaded[i]) ensurePolaroidSlotLoaded(i);
  }
}
static void polaroidLazyLoadTask(void *) {
  // v43.3 Core 0 idle-priority background Polaroid pixel pre-loader:
  // Keeps cold boot ~1s faster while silently hydrating all saved snapshots after Frame 1!
  while (audioBakerRunning) vTaskDelay(pdMS_TO_TICKS(40));
  vTaskDelay(pdMS_TO_TICKS(600));
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (!polaroidStore.isReady()) break;
    if (polaroidMetas[i].valid && !polaroidSlotLoaded[i] && polaroidGallery[i]) {
      if (polaroidMutex && xSemaphoreTake(polaroidMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        if (polaroidMetas[i].valid && !polaroidSlotLoaded[i]) {
          if (polaroidStore.loadSingleSlot(polaroidDiskIdx[i], polaroidGallery[i])) {
            polaroidSlotLoaded[i] = true;
          }
        }
        xSemaphoreGive(polaroidMutex);
      }
      vTaskDelay(pdMS_TO_TICKS(18));
    }
  }
  polaroidBgLoading = false;
  vTaskDelete(nullptr);
}
static void savePolaroidSnapshot(const uint16_t *src, bool persistFlash = true) {
  if (!src) return;
  const uint8_t physIdx = polaroidGalleryHead;
  uint16_t *dst = polaroidGallery[physIdx];
  if (!dst) return;
  // Detect any remapped disk slot (e.g. legacy 6-slot migration or missing-file recovery) and hydrate before persisting!
  bool needFullRewrite = false;
  if (persistFlash) {
    for (int k = 0; k < PolaroidGalleryCap; ++k) {
      if (k != int(physIdx) && polaroidMetas[k].valid && polaroidDiskIdx[k] != uint8_t(k)) {
        needFullRewrite = true;
        break;
      }
    }
    if (needFullRewrite) {
      ensureAllPolaroidsLoaded();
    }
  }
  if (polaroidMutex) xSemaphoreTake(polaroidMutex, pdMS_TO_TICKS(1500));
  aquarium::fastCopyFrame(dst, src, aquarium::W * aquarium::H * sizeof(uint16_t));
  polaroidMetas[physIdx].year = rtcDate.valid() ? rtcDate.year : 0;
  polaroidMetas[physIdx].month = rtcDate.valid() ? rtcDate.month : 0;
  polaroidMetas[physIdx].day = rtcDate.valid() ? rtcDate.day : 0;
  polaroidMetas[physIdx].shotNum = persistFlash ? ++polaroidTotalShots : polaroidTotalShots;
  polaroidMetas[physIdx].valid = 1;
  polaroidSlotLoaded[physIdx] = true;
  polaroidDiskIdx[physIdx] = physIdx;
  polaroidGalleryHead = uint8_t((polaroidGalleryHead + 1) % PolaroidGalleryCap);
  if (polaroidGalleryCount < PolaroidGalleryCap) ++polaroidGalleryCount;
  if (persistFlash && polaroidStore.isReady()) {
    while (audioBakerRunning) delay(10);
    waitLcdIdle();
    bool ok = false;
    if (needFullRewrite) {
      for (int k = 0; k < PolaroidGalleryCap; ++k) polaroidDiskIdx[k] = uint8_t(k);
      ok = polaroidStore.rewriteAll(polaroidGallery, polaroidMetas, polaroidGalleryCount, polaroidGalleryHead, polaroidTotalShots);
    } else {
      ok = polaroidStore.saveSlot(physIdx, dst, polaroidMetas, polaroidGalleryCount, polaroidGalleryHead, polaroidTotalShots);
    }
    power.noteLoadBurst(millis(), 4500UL);
    Serial.printf("aquarium polaroid saved slot=%u count=%u shot=#%u ffat=%d%s\n",
                  unsigned(physIdx), unsigned(polaroidGalleryCount), unsigned(polaroidTotalShots),
                  ok ? 1 : 0, needFullRewrite ? " (repacked)" : "");
  }
  if (polaroidMutex) xSemaphoreGive(polaroidMutex);
}
static int polaroidPhysicalIndex(int newestSlot) {
  if (polaroidGalleryCount == 0 || newestSlot < 0 || newestSlot >= polaroidGalleryCount) return -1;
  return (int(polaroidGalleryHead) + PolaroidGalleryCap - 1 - newestSlot) % PolaroidGalleryCap;
}
static const uint16_t *getPolaroidSlot(int slot) {
  const int idx = polaroidPhysicalIndex(slot);
  if (idx < 0) return nullptr;
  ensurePolaroidSlotLoaded(idx);
  return polaroidGallery[idx];
}
static aquarium::PolaroidMeta getPolaroidMeta(int slot) {
  const int idx = polaroidPhysicalIndex(slot);
  return idx >= 0 ? polaroidMetas[idx] : aquarium::PolaroidMeta{};
}
static void deletePolaroidSlot(uint8_t newestSlot) {
  if (polaroidGalleryCount == 0 || newestSlot >= polaroidGalleryCount) return;
  ensureAllPolaroidsLoaded();
  if (polaroidMutex) xSemaphoreTake(polaroidMutex, pdMS_TO_TICKS(1500));
  const int dropPhys = polaroidPhysicalIndex(int(newestSlot));
  if (dropPhys < 0) { if (polaroidMutex) xSemaphoreGive(polaroidMutex); return; }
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
    polaroidSlotLoaded[i] = (i < keepCnt);
    polaroidDiskIdx[i] = uint8_t(i);
  }
  polaroidGalleryCount = uint8_t(keepCnt);
  polaroidGalleryHead = uint8_t(keepCnt % PolaroidGalleryCap);
  if (albumIdx >= polaroidGalleryCount && polaroidGalleryCount > 0) albumIdx = polaroidGalleryCount - 1;
  if (polaroidStore.isReady()) {
    waitLcdIdle();
    polaroidStore.rewriteAll(polaroidGallery, polaroidMetas, polaroidGalleryCount, polaroidGalleryHead, polaroidTotalShots);
  }
  if (polaroidMutex) xSemaphoreGive(polaroidMutex);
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
      aquarium::fastCopyFrame(presentFrame, frame, aquarium::W * aquarium::H * sizeof(uint16_t));
    }
    xSemaphoreGive(lcdStartSem);
    return micros() - t0;
  }
  LCD_DrawLandscape(frame);
  const uint32_t dt = micros() - t0;
  lastLcdPushUs = dt;
  return dt;
}

static void fadeBacklight(float from, float to, uint16_t durationMs = 320) {
  constexpr int Steps = 32;
  const uint16_t stepMs = std::max<uint16_t>(4, durationMs / Steps);
  for (int i = 1; i <= Steps; ++i) {
    feedWdt();
    const float t = float(i) / float(Steps);
    const float eased = 0.5f - 0.5f * cosf(t * 3.1415926f);
    const float val = from + (to - from) * eased;
    Set_Backlight_Fine(val);
    delay(stepMs);
  }
  Set_Backlight_Fine(to);
  smoothBrightness = to;
  appliedBrightness = static_cast<uint8_t>(std::max(0.0f, std::min(100.0f, to + 0.5f)));
  appliedDuty10 = aquarium::perceptualBacklightDuty10Bit(smoothBrightness);
}

__attribute__((noinline))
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
  if (!guide.overlayOpen()) silentDiagProf = true;
  Serial.printf(
      "aquarium uptime_ms=%lu frames=%lu fps=%.2f render_avg_us=%lu "
      "lcd_sync_us=%lu lcd_spi_us=%lu async=%d work_p95_ms%s%lu heap=%u psram_free=%u touch=%s taps=%lu rtc_min=%d date=%04u-%02u-%02u days=%u temp=%d weather=%u imu_samples=%lu shakes=%lu accel=%.2f,%.2f,%.2f tilt=%.2f,%.2f fish=%u babies=%u sheltered=%u grass=%u peeking=%u quiet=%d muted=%d vol=%u ambient=%d theme=%u air=%u alarm=%d pomo=%u wonder=%u brightness=%u vbat=%.2fV pct=%d usb=%d pmode=%u\n",
      (unsigned long)nowMs, (unsigned long)totalFrames, sampleFrames * 1000.0 / elapsed,
      (unsigned long)(sampleFrames ? renderTotalUs / sampleFrames : 0),
      (unsigned long)(sampleFrames ? transferTotalUs / sampleFrames : 0),
      (unsigned long)lastLcdPushUs, lcdAsyncReady ? 1 : 0,
      counted < threshold ? ">=" : "<=", (unsigned long)p95Bucket,
      unsigned(ESP.getFreeHeap()), unsigned(ESP.getFreePsram()), touchReady ? "CST3530" : "unavailable",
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

static bool suppressTouchUntilRelease = false;
static uint8_t suppressReleaseSamples = 0;
static uint32_t suppressTouchDeadlineMs = 0;
static void performSoftCacheReset();

__attribute__((noinline))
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
    guide.cancel();
    dragGesture.cancel(scene);
    suppressTouchUntilRelease = true;
    suppressReleaseSamples = 0;
    suppressTouchDeadlineMs = millis() + 1500UL;
    Serial.println("aquarium sunrise alarm dismissed by touch");
    return;
  }
  if (suppressTouchUntilRelease) {
    const uint32_t tNow = millis();
    if (int32_t(tNow - suppressTouchDeadlineMs) >= 0) {
      suppressTouchUntilRelease = false;
      suppressReleaseSamples = 0;
    } else if (pressed) {
      suppressReleaseSamples = 0;
      return;
    } else {
      if (++suppressReleaseSamples >= 3 || digitalRead(CST3530_INT_PIN) == HIGH) {
        suppressTouchUntilRelease = false;
        suppressReleaseSamples = 0;
      }
      return;
    }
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
      scene.cheerCrab();
      Serial.println("aquarium crab cheered!");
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
        markSettingsNvsDirty(SetBitAirMode, nowMs);
        Serial.printf("aquarium air stone tapped mode=%u\n", unsigned(scene.airStoneLevel()));
      } else if (tapWhich == T::Snail && scene.tapSnail(propTap.x, propTap.y)) {
        Serial.println("aquarium snail tapped");
      } else if (tapWhich == T::Grass || tapWhich == T::WaterPlant) {
        if (!scene.wipeMist(propTap.x, propTap.y) && !scene.interact(propTap.x, propTap.y)) {
          scene.tapWater(propTap.x, propTap.y);
        }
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
  const unsigned curGuidePage = guide.page();
  const bool curPageUnlocked = (curGuidePage >= aquarium::TotalSpeciesCount) || scene.isUnlocked(curGuidePage);
  const bool curCanHat = (curGuidePage < aquarium::TotalSpeciesCount) && curPageUnlocked &&
                         (scene.affectionStars(curGuidePage) >= 3);
  Action action = guide.sample(pressed ? &location : nullptr, millis(),
                               !scene.hudVisible(), scene.clockPillVisible(),
                               scene.pureView() == aquarium::PureViewMode::BigClock,
                               scene.ambientMode() == aquarium::AmbientMode::Jukebox,
                               scene.bigClockStyle() == aquarium::BigClockStyle::AnalogDial,
                               scene.isNightlightMode(), curPageUnlocked, curCanHat,
                               scene.currentClockMinutes() < 0);
  // Zero-lag hardware tap release: when CST3530 INT pin is already HIGH (finger physically off glass) and the
  // controller reported 0 touches, verify once after 3ms instead of waiting 3 full render frames (105..300ms -> ~6ms)!
  if (!pressed && action == Action::None && guide.isHeld() && digitalRead(CST3530_INT_PIN) == HIGH) {
    delay(3);
    if (digitalRead(CST3530_INT_PIN) == HIGH && Touch2_Read_Data()) {
      uint16_t rx2 = 0, ry2 = 0;
      uint8_t pts2 = 0;
      if (!Touch2_Get_XY(&rx2, &ry2, nullptr, &pts2, 1)) {
        const uint32_t relMs = millis();
        for (int k = 0; k < 2 && guide.isHeld() && action == Action::None; ++k) {
          action = guide.sample(nullptr, relMs,
                                !scene.hudVisible(), scene.clockPillVisible(),
                                scene.pureView() == aquarium::PureViewMode::BigClock,
                                scene.ambientMode() == aquarium::AmbientMode::Jukebox,
                                scene.bigClockStyle() == aquarium::BigClockStyle::AnalogDial,
                                scene.isNightlightMode(), curPageUnlocked, curCanHat,
                                scene.currentClockMinutes() < 0);
        }
      }
    }
  }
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
    power.noteLoadBurst(nowMs, 4000UL);
    scene.setBrightnessNormalized(guide.sliderNormalized());
  } else if (action == Action::BrightnessSlideEnd) {
    lastManualBrightMs = nowMs;
    hasManualBright = true;
    power.noteLoadBurst(nowMs, 4000UL);
    markSettingsNvsDirty(SetBitBright, nowMs);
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
    markSettingsNvsDirty(SetBitVolMute, nowMs);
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
    audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
    audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
    markSettingsNvsDirty(SetBitQuiet | SetBitBright, nowMs);
    Serial.printf("aquarium quiet=%d curtain=%d muted=%d manual_mute=%d day_bright=%u night_bright=%u\n",
                  scene.isQuiet(), scene.isCurtainActive(), scene.isMuted(), scene.isManualMuted(),
                  scene.dayBrightnessValue(), scene.nightBrightnessValue());
  } else if (action == Action::CycleWeatherMode) {
    scene.cycleWeatherOverride();
    markSettingsNvsDirty(SetBitWxMode, nowMs);
    Serial.printf("aquarium wx_mode=%u live_wx=%u\n",
                  static_cast<unsigned>(scene.weatherOverride()),
                  static_cast<unsigned>(scene.liveWeatherKind()));
  } else if (action == Action::ToggleMute) {
    scene.toggleMute();
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    markSettingsNvsDirty(SetBitVolMute, nowMs);
    if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium muted=%d manual=%d vol=%u\n",
                  scene.isMuted(), scene.isManualMuted(), scene.volume());
  } else if (action == Action::ToggleAmbient) {
    scene.cycleAmbientMode();
    if (guide.activePopup() == aquarium::FishGuide::Popup::Volume &&
        scene.ambientMode() != aquarium::AmbientMode::Off && scene.isMuted()) {
      scene.setMuted(false);
      markSettingsNvsDirty(SetBitVolMute, nowMs);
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
    markSettingsNvsDirty(SetBitAmbPreset, nowMs);
    Serial.printf("aquarium amb_mode=%u muted=%d\n", static_cast<unsigned>(scene.ambientMode()), scene.isMuted());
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
    markSettingsNvsDirty(SetBitPureView, nowMs);
    Serial.printf("aquarium pure_view=%u\n", static_cast<unsigned>(scene.pureView()));
  } else if (action == Action::CycleClockStyle || action == Action::CycleClockStylePrev) {
    if (fadeFrame) {
      const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
      memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
      uiFadeStep = 1;
    }
    scene.cycleBigClockStyle(action == Action::CycleClockStylePrev ? -1 : 1);
    markSettingsNvsDirty(SetBitClockSty, nowMs);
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
    markSettingsNvsDirty(SetBitPureView, nowMs);
    Serial.printf("aquarium pure_view quick=%u\n", static_cast<unsigned>(scene.pureView()));
  } else if (action == Action::ToggleGlassMist) {
    scene.setGlassMistEnabled(!scene.isGlassMistEnabled());
    markSettingsNvsDirty(SetBitGlassMist, nowMs);
    Serial.printf("aquarium glass_mist=%d\n", scene.isGlassMistEnabled());
  } else if (action == Action::CycleHydrate) {
    scene.cycleHydrateMinutes();
    markSettingsNvsDirty(SetBitHydrate, nowMs);
    Serial.printf("aquarium hydrate_m=%u\n", scene.hydrateMinutes());
  } else if (action == Action::PeekHud) {
    scene.peekHud(6.0f);
    Serial.println("aquarium pure_view HUD peek 6s");
  } else if (action == Action::CycleBrightness) {
    lastManualBrightMs = nowMs;
    hasManualBright = true;
    scene.cycleBrightnessStep();
    markSettingsNvsDirty(SetBitBright, nowMs);
    Serial.printf("aquarium bright day=%u night=%u\n",
                  scene.dayBrightnessValue(), scene.nightBrightnessValue());
  } else if (action == Action::ToggleAutoDim) {
    scene.setAutoDim(!scene.isAutoDimEnabled());
    lastManualBrightMs = 0;
    hasManualBright = false;
    markSettingsNvsDirty(SetBitAutoDim, nowMs);
    Serial.printf("aquarium auto_dim=%d\n", scene.isAutoDimEnabled());
  } else if (action == Action::CycleAlarm) {
    scene.cycleAlarmPreset();
    markSettingsNvsDirty(SetBitAlarm, nowMs);
    Serial.printf("aquarium alarm on=%d time=%02u:%02u\n",
                  scene.isAlarmEnabled(), unsigned(scene.alarmHourValue()), unsigned(scene.alarmMinuteValue()));
  } else if (action == Action::ToggleAutoDay) {
    scene.setAutoDayNight(!scene.isAutoDayNight());
    markSettingsNvsDirty(SetBitAutoDay, nowMs);
    Serial.printf("aquarium auto_day=%d curtain=%d\n", scene.isAutoDayNight(), scene.isCurtainActive());
  } else if (action == Action::ToggleBubbleClock) {
    scene.setShowBubbleClock(!scene.isBubbleClockShown());
    markSettingsNvsDirty(SetBitShowClock, nowMs);
    Serial.printf("aquarium show_clock=%d\n", scene.isBubbleClockShown());
  } else if (action == Action::ToggleHourlyChime) {
    scene.setHourlyChimeEnabled(!scene.isHourlyChimeEnabled());
    markSettingsNvsDirty(SetBitHrChime, nowMs);
    if (scene.isHourlyChimeEnabled() && !scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::ChimeBell);
    Serial.printf("aquarium hr_chime=%d\n", scene.isHourlyChimeEnabled());
  } else if (action == Action::CycleAutoSleep) {
    scene.cycleAutoSleep();
    markSettingsNvsDirty(SetBitAutoSleep, nowMs);
    Serial.printf("aquarium auto_sleep=%u min\n", scene.autoSleepMinutes());
  } else if (action == Action::CycleTheme) {
    scene.cycleTheme();
    audio.setTheme(scene.theme());
    markSettingsNvsDirty(SetBitTheme | SetBitAmbPreset, nowMs);
    Serial.printf("aquarium theme=%u preset=%u\n", static_cast<unsigned>(scene.theme()),
                  static_cast<unsigned>(scene.currentEcoPreset()));
  } else if (action == Action::CycleEcoPreset) {
    scene.cycleEcoPreset();
    audio.setMuted(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    audio.setTheme(scene.theme());
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    markSettingsNvsDirty(SetBitTheme | SetBitAmbPreset, nowMs);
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
    markSettingsNvsDirty(SetBitTheme | SetBitAmbPreset, nowMs);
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
      const bool ok = writeRtcDateTime(rtcDate.year, rtcDate.month, rtcDate.day, h, m, 0);
      const bool wasUncal = (rtcMinutes < 0);
      rtcMinutes = editClockMin;
      savedLastClockMin = editClockMin;
      lastClockMs = millis();
      if (rtcDate.valid()) setSysClockAnchor(rtcDate.year, rtcDate.month, rtcDate.day, h, m, 0);
      if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
      scene.applyClockMinutes(rtcMinutes, wasUncal);
      audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
      audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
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
      if (progressReady && progressStore.putUInt("pinned_mask", scene.pinnedMask()) == sizeof(uint32_t)) {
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
      saveHatsNow();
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
      if (guide.previewResetting()) {
        if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater, 0.0f);
      } else {
        scene.addAffection(guide.page(), 1);
        audio.play(aquarium::Scene::guidePokeSound(static_cast<uint8_t>(guide.page())));
        Serial.printf("guide poked species=%u\n", guide.page() + 1);
      }
    } else if (!scene.isMuted() && scene.volume() > 0) {
      audio.play(aquarium::SoundEvent::SurfaceKiss, 0.0f);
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
    if (!wasOpen && guide.opened()) {
      if (scene.hasUnreadDiscovery() && pendingDiscoverySpecies >= 0 &&
          pendingDiscoverySpecies < aquarium::TotalSpeciesCount) {
        guide.setPage(static_cast<unsigned>(pendingDiscoverySpecies));
        pendingDiscoverySpecies = -1;
      }
      scene.clearUnreadDiscovery();
    }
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
    // v37.0 NVS wear-leveling: debounce guide_page into saveProgressIfDue() (10s) & sleep/shutdown flush
    // instead of stalling SPI Flash on every rapid page flip!
    guidePageDirty = (guide.page() != savedGuidePage);
  }
}

static bool loadProgress() {
  if (!progressReady) progressReady = progressStore.begin("aquarium", false);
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
    savedGuidePage = progressStore.getUInt("guide_page", 0);
    guide.setPage(savedGuidePage);
    guidePageDirty = false;
    const int8_t savedTemp = progressStore.getChar("temp_c", aquarium::Scene::InvalidTempC);
    const uint8_t savedWk = progressStore.getUChar("weather_k", 0);
    if (savedTemp != aquarium::Scene::InvalidTempC && savedTemp >= -60 && savedTemp <= 65 && savedWk <= 5) {
      scene.setLiveWeather(savedTemp, static_cast<aquarium::WeatherKind>(savedWk));
    }
    const uint8_t savedWxMode = progressStore.getUChar("wx_mode", 0);
    if (savedWxMode < aquarium::WeatherOverrideCount) {
      scene.setWeatherOverride(static_cast<aquarium::WeatherOverride>(savedWxMode), false);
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
    savedTzOffsetSec = aquarium::clampTzOffsetSec(progressStore.getInt("tz_off", 8 * 3600));
    scene.setNetworkInfo(wifiSsid[0] ? wifiSsid : wifiSsid2, savedSyncMin);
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
  bool okProg = false;
  if (size == sizeof(record)) {
    okProg = progressStore.getBytes("progress", record, size) == size
          && aquarium::restoreProgress(scene, record);
  } else {
    aquarium::LegacyProgressRecord legacy{};
    okProg = size == sizeof(legacy) && progressStore.getBytes("progress", legacy, size) == size
          && aquarium::restoreProgress(scene, legacy);
  }
  prevUnlockedHidden = scene.unlockedHidden;
  pendingDiscoverySpecies = -1;
  return okProg;
}

__attribute__((noinline))
static void flushSettingsNvsIfDue(uint32_t nowMs, bool force) {
  if (!progressReady || settingsNvsMask == 0u) return;
  if (!force && (nowMs - settingsDirtySinceMs) < 1500UL) return;
  const uint32_t m = settingsNvsMask;
  settingsNvsMask = 0u;
  if (m & SetBitBright) {
    progressStore.putUChar("day_bright", scene.dayBrightnessValue());
    progressStore.putUChar("night_bright", scene.nightBrightnessValue());
  }
  if (m & SetBitVolMute) {
    progressStore.putBool("muted", scene.isManualMuted());
    progressStore.putUChar("volume", scene.storedVolume());
  }
  if (m & SetBitQuiet) progressStore.putBool("quiet", scene.isQuiet());
  if (m & SetBitAmbPreset) {
    progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode()));
    progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
  }
  if (m & SetBitPureView) progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView()));
  if (m & SetBitClockSty) progressStore.putUChar("clock_sty", static_cast<uint8_t>(scene.bigClockStyle()));
  if (m & SetBitGlassMist) progressStore.putBool("glass_mist", scene.isGlassMistEnabled());
  if (m & SetBitHydrate) progressStore.putUChar("hydrate_m", scene.hydrateMinutes());
  if (m & SetBitAutoDim) progressStore.putBool("auto_dim", scene.isAutoDimEnabled());
  if (m & SetBitAlarm) {
    progressStore.putBool("alarm_on", scene.isAlarmEnabled());
    progressStore.putUShort("alarm_hm", static_cast<uint16_t>(scene.alarmMinutesOfDay()));
  }
  if (m & SetBitAutoDay) progressStore.putBool("auto_day", scene.isAutoDayNight());
  if (m & SetBitShowClock) progressStore.putBool("show_clock", scene.isBubbleClockShown());
  if (m & SetBitHrChime) progressStore.putBool("hr_chime", scene.isHourlyChimeEnabled());
  if (m & SetBitAutoSleep) progressStore.putUChar("auto_sleep", scene.autoSleepMinutes());
  if (m & SetBitTheme) progressStore.putUChar("theme", static_cast<uint8_t>(scene.theme()));
  if (m & SetBitAirMode) progressStore.putUChar("air_m", scene.airStoneLevel());
  if (m & SetBitWxMode) progressStore.putUChar("wx_mode", static_cast<uint8_t>(scene.weatherOverride()));
}

__attribute__((noinline))
static void saveProgressIfDue(uint32_t now, bool force = false) {
  const bool urgentDirty = progressDirty || guidePageDirty || scene.wonderDirty || scene.statsDirty ||
                           scene.layoutDirty || scene.sceneryDirty || scene.lastFedDirty || scene.lastPearlDirty ||
                           scene.digestStampDirty || scene.pinnedDirty || scene.dailyGoalsDirty || scene.hatsDirty ||
                           scene.bottleNotesDirty || scene.nicknamesDirty || scene.badgesDirty || scene.ecoDirty ||
                           scene.nightlightToneDirty || scene.focusWeekDirty ||
                           (scene.collectionDirty && (scene.unlockedHidden != prevUnlockedHidden || scene.customRoster));
  if (!progressReady || (!urgentDirty && !scene.collectionDirty)) return;
  // Purely passive background affection ticks debounce to 60s (eliminates 10s NVS Flash write stalls while still flushing immediately on shutdown/sleep/unlock!).
  const uint32_t minInterval = urgentDirty ? 10000UL : 60000UL;
  if (!force && now - lastSaveMs < minInterval) return;
  // Defer non-critical NVS flash writes while fish are actively chasing pellets (eliminates mid-feeding SPI stall!).
  if (!force && scene.hasActiveFood() && now - lastSaveMs < 30000UL) return;
  lastSaveMs = now;
  if (guidePageDirty) {
    const unsigned curPage = guide.page();
    if (curPage == savedGuidePage || progressStore.putUInt("guide_page", curPage) == sizeof(uint32_t)) {
      savedGuidePage = curPage;
      guidePageDirty = false;
    }
  }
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
    const bool sOk = progressStore.putBytes("stats", srec, sizeof(srec)) == sizeof(srec);
    const bool mOk = progressStore.putUInt("f_tot_m", scene.totalFocusMinutes) == sizeof(uint32_t);
    const bool cOk = progressStore.putUShort("f_tod_c", scene.todayFocusCount) == sizeof(uint16_t);
    const bool dOk = progressStore.putUInt("f_tod_d", scene.todayFocusDate) == sizeof(uint32_t);
    if (sOk && mOk && cOk && dOk) {
      scene.statsDirty = false;
      Serial.printf("aquarium stats saved days=%u meals=%lu focus=%lu clean=%lu\n",
                    unsigned(scene.companionDays), (unsigned long)scene.meals,
                    (unsigned long)scene.focusSessions, (unsigned long)scene.mistCleans);
    }
  }
  if (scene.lastFedDirty && scene.lastFedDate() >= 20240101u) {
    if (progressStore.putUInt("last_fed_d", scene.lastFedDate()) == sizeof(uint32_t)) {
      scene.lastFedDirty = false;
    }
  }
  if (scene.lastPearlDirty && scene.lastPearlDate() >= 20240101u) {
    if (progressStore.putUInt("last_pearl_d", scene.lastPearlDate()) == sizeof(uint32_t)) {
      scene.lastPearlDirty = false;
    }
  }
  if (scene.digestStampDirty && scene.digestDate() >= 20240101u && scene.digestMinutes() >= 0) {
    const bool dOk = progressStore.putUInt("dig_d", scene.digestDate()) == sizeof(uint32_t);
    const bool mOk = progressStore.putShort("dig_m", scene.digestMinutes()) == sizeof(int16_t);
    if (dOk && mOk) scene.digestStampDirty = false;
  }
  if (scene.layoutDirty) {
    aquarium::LayoutRecord lrec;
    aquarium::encodeLayout(scene, lrec);
    const bool lOk = progressStore.putBytes("layout", lrec, sizeof(lrec)) == sizeof(lrec);
    const bool cOk = progressStore.putShort("chest_x", static_cast<int16_t>(scene.chestPositionX() + 0.5f)) == sizeof(int16_t);
    const bool aOk = progressStore.putShort("air_x", static_cast<int16_t>(scene.airStonePositionX() + 0.5f)) == sizeof(int16_t);
    const bool mOk = progressStore.putUChar("air_m", scene.airStoneLevel()) == 1;
    if (lOk && cOk && aOk && mOk) {
      scene.layoutDirty = false;
      Serial.printf("aquarium layout saved cave=%d clam=%.0f anem=%.0f chest=%.0f air=%.0f\n",
                    scene.cavePositionX(), scene.clamPositionX(), scene.anemonePositionX(),
                    scene.chestPositionX(), scene.airStonePositionX());
    }
  }
  if (scene.pinnedDirty) {
    if (progressStore.putUInt("pinned_mask", scene.pinnedMask()) == sizeof(uint32_t)) {
      scene.pinnedDirty = false;
    }
  }
  if (scene.dailyGoalsDirty) {
    const bool dOk = progressStore.putUInt("dg_date", scene.dailyGoalDate()) == sizeof(uint32_t);
    const bool mOk = progressStore.putUChar("dg_mask", scene.dailyGoalMask()) == 1;
    if (dOk && mOk) scene.dailyGoalsDirty = false;
  }
  if (scene.hatsDirty) {
    saveHatsNow();
  }
  if (scene.bottleNotesDirty) {
    saveBottleNotesNow();
  }
  if (scene.nicknamesDirty) {
    saveFishNicknamesNow();
  }
  if (scene.badgesDirty) {
    const bool bOk = progressStore.putUChar("badges_m", scene.milestoneBadgesMask()) == 1;
    const bool wOk = progressStore.putUShort("wishes_c", scene.starWishCount()) == sizeof(uint16_t);
    if (bOk && wOk) scene.badgesDirty = false;
  }
  if (scene.ecoDirty) {
    aquarium::EcoRecord erec{};
    aquarium::encodeEco(scene, erec);
    if (progressStore.putBytes("eco_v1", erec, sizeof(erec)) == sizeof(erec)) {
      scene.ecoDirty = false;
    }
  }
  if (scene.nightlightToneDirty) {
    if (progressStore.putUChar("nl_tone", scene.nightlightColorTone()) == 1) {
      scene.nightlightToneDirty = false;
    }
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
                             uint8_t hour, uint8_t minute, uint8_t second) {
  for (int attempt = 0; attempt < 3; ++attempt) {
    if (attempt > 0) delay(2);
    Wire.beginTransmission(0x51);
    Wire.write(0x00);
    Wire.write(0x00); // Control_1: running, 24h mode
    if (Wire.endTransmission() != 0) continue;
    Wire.beginTransmission(0x51);
    Wire.write(0x04);
    Wire.write(aquarium::encodeBcd(second) & 0x7f); // clears OS flag
    Wire.write(aquarium::encodeBcd(minute));
    Wire.write(aquarium::encodeBcd(hour));
    if (aquarium::isValidCivilDate(year, month, day)) {
      Wire.write(aquarium::encodeBcd(day));
      Wire.write(0x00); // Weekday (unused)
      Wire.write(aquarium::encodeBcd(month));
      Wire.write(aquarium::encodeBcd(static_cast<uint8_t>(year - 2000)));
    }
    if (Wire.endTransmission() == 0) return true;
  }
  return false;
}

static void applyNetworkSyncResult(const aquarium::NetSyncResult &res, bool interactive, bool usedBackup = false) {
  if (res.hasTzOffset) {
    const int32_t cleanTz = aquarium::clampTzOffsetSec(res.tzOffsetSec, savedTzOffsetSec);
    if (cleanTz != savedTzOffsetSec) {
      savedTzOffsetSec = cleanTz;
      if (progressReady) progressStore.putInt("tz_off", savedTzOffsetSec);
    }
  }
  if (res.hasTime) {
    const bool wasUncalibrated = (rtcMinutes < 0);
    const int prevRtcMin = rtcMinutes;
    const bool ok = writeRtcDateTime(res.year, res.month, res.day, res.hour, res.minute, res.second);
    rtcDate = {res.year, res.month, res.day};
    rtcMinutes = int(res.hour) * 60 + int(res.minute);
    savedLastClockMin = rtcMinutes;
    lastClockMs = millis();
    bootSyncSucceededTime = true;
    setSysClockAnchor(res.year, res.month, res.day, res.hour, res.minute, res.second);
    if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
    scene.applyCalendarDate(rtcDate);
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    scene.applyClockMinutes(rtcMinutes, wasUncalibrated);
    audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
    audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
    if (editClockMin < 0 || editClockMin == prevRtcMin) editClockMin = rtcMinutes;
    Serial.printf("aquarium time synced (%s tz=%+ldm) %04u-%02u-%02u %02u:%02u:%02u rtc_ok=%d days=%u\n",
                  res.timeFromHttpDate ? "http-date" : "ntp",
                  static_cast<long>(res.tzOffsetSec / 60),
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
    const char *activeSsid = (usedBackup && wifiSsid2[0]) ? wifiSsid2 : (wifiSsid[0] ? wifiSsid : wifiSsid2);
    scene.setNetworkInfo(activeSsid, syncedAt);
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
                                                   nullptr, bgNetTimeoutMs, &bgNetSyncCancel,
                                                   &usedBak, savedTzOffsetSec);
  bgNetSyncResult = res;
  bgNetUsedBackup = usedBak;
  bgNetMinStack = uxTaskGetStackHighWaterMark(nullptr);
  __sync_synchronize();
  bgNetSyncDone = true;
  bgNetSyncRunning = false;
  vTaskDelete(nullptr);
}

static bool startBackgroundNetSync(uint32_t timeoutMs = 9500) {
  if (bgNetSyncRunning || (!wifiSsid[0] && !wifiSsid2[0])) return false;
  restoreActiveCpuClock();
  // Keep 17.1 KB fish3dZBufSram resident in internal SRAM during background Wi-Fi sync so FPS stays 25-35+ instead of 12 FPS!
  // Only drop hotPropSramBuf if contiguous internal SRAM is tight (< 40 KB).
  if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 40000u) {
    releaseHotSramCaches(true);
  }
  strncpy(bgNetSsid, wifiSsid, sizeof(bgNetSsid) - 1);
  bgNetSsid[sizeof(bgNetSsid) - 1] = '\0';
  strncpy(bgNetPass, wifiPass, sizeof(bgNetPass) - 1);
  bgNetPass[sizeof(bgNetPass) - 1] = '\0';
  strncpy(bgNetSsid2, wifiSsid2, sizeof(bgNetSsid2) - 1);
  bgNetSsid2[sizeof(bgNetSsid2) - 1] = '\0';
  strncpy(bgNetPass2, wifiPass2, sizeof(bgNetPass2) - 1);
  bgNetPass2[sizeof(bgNetPass2) - 1] = '\0';
  bgNetTimeoutMs = timeoutMs;
  bgNetUsedBackup = false;
  bgNetSyncCancel = false;
  bgNetSyncDone = false;
  bgNetSyncRunning = true;
  lastNetSyncMs = millis();
  // Priority 0 (tskIDLE_PRIORITY) on Core 0 so Wi-Fi scan/HTTP NEVER preempts priority-2 audio or LCD SPI!
  if (xTaskCreatePinnedToCore(bgNetSyncTask, "aq_netsync", 7168, nullptr, tskIDLE_PRIORITY, nullptr, 0) != pdPASS) {
    bgNetSyncRunning = false;
    allocHotSramCaches();
    Serial.println("aquarium bg net sync: task create failed");
    return false;
  }
  Serial.printf("aquarium bg net sync started ssid=%s bak=%s heap=%u blk=%u\n",
                bgNetSsid[0] ? bgNetSsid : "-", bgNetSsid2[0] ? bgNetSsid2 : "-",
                unsigned(ESP.getFreeHeap()),
                unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
  return true;
}

static void cancelAndWaitBgNetSync(uint32_t maxWaitMs, void (*tickCb)() = nullptr) {
  if (!bgNetSyncRunning) return;
  bgNetSyncCancel = true;
  const uint32_t t0 = millis();
  while (bgNetSyncRunning && millis() - t0 < maxWaitMs) {
    feedWdt();
    if (tickCb) tickCb();
    delay(20);
  }
  if (!bgNetSyncRunning) bgNetSyncDone = false;
}

static void pollBackgroundNetSync() {
  if (!bgNetSyncDone) return;
  __sync_synchronize();
  bgNetSyncDone = false;
  const auto res = bgNetSyncResult;
  const bool usedBak = bgNetUsedBackup;
  Serial.printf("aquarium bg net sync finished connected=%d bak=%d time=%d(%s) weather=%d stack_hwm=%u heap=%u\n",
                res.connected ? 1 : 0, usedBak ? 1 : 0, res.hasTime ? 1 : 0,
                res.timeFromHttpDate ? "http" : "ntp", res.hasWeather ? 1 : 0,
                unsigned(bgNetMinStack), unsigned(ESP.getFreeHeap()));
  applyNetworkSyncResult(res, false, usedBak);
  allocHotSramCaches();
}

__attribute__((noinline))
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
                wifiSsid[0] ? wifiSsid : "-", wifiSsid2[0] ? wifiSsid2 : "-", interactive ? 1 : 0);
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
  bool usedBak = false;
  if (bgNetSyncRunning && !bgNetSyncCancel &&
      strcmp(bgNetSsid, wifiSsid) == 0 && strcmp(bgNetPass, wifiPass) == 0 &&
      strcmp(bgNetSsid2, wifiSsid2) == 0 && strcmp(bgNetPass2, wifiPass2) == 0) {
    // Reuse the in-flight background sync cleanly instead of spawning a second Wi-Fi session.
    while (bgNetSyncRunning) {
      if (uiCb) uiCb();
      delay(20);
    }
    __sync_synchronize();
    bgNetSyncDone = false;
    res = bgNetSyncResult;
    usedBak = bgNetUsedBackup;
  } else {
    cancelAndWaitBgNetSync(5000, uiCb);
    res = aquarium::syncNtpAndWeatherDual(wifiSsid, wifiPass, wifiSsid2, wifiPass2, uiCb,
                                          interactive ? 11000 : 9500, nullptr, &usedBak, savedTzOffsetSec);
  }
  audio.resume(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  if (interactive) guide.close();
  applyNetworkSyncResult(res, interactive, usedBak);
  allocHotSramCaches();
  lastFrameUs = micros();
}

__attribute__((noinline))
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

static void saveHatsNow() {
  if (!progressReady) return;
  const bool hatsOk = progressStore.putBytes("hats", scene.allSpeciesHats(), aquarium::TotalSpeciesCount) == aquarium::TotalSpeciesCount;
  const bool crabOk = progressStore.putUChar("crab_hat", scene.crabHat()) == 1;
  if (hatsOk && crabOk) scene.hatsDirty = false;
}

static void saveBottleNotesNow() {
  if (!progressReady) return;
  bool allOk = true;
  for (int ni = 0; ni < aquarium::Scene::MaxBottleNotes; ++ni) {
    char key[10];
    snprintf(key, sizeof(key), "bnote%d", ni);
    const auto *bn = scene.customBottleNote(unsigned(ni));
    if (bn && bn->active) {
      if (progressStore.putBytes(key, bn, sizeof(*bn)) != sizeof(*bn)) allOk = false;
    } else if (progressStore.isKey(key)) {
      if (!progressStore.remove(key)) allOk = false;
    }
  }
  if (allOk) scene.bottleNotesDirty = false;
}

static void saveFishNicknamesNow() {
  if (!progressReady) return;
  bool allOk = true;
  for (int fi = 0; fi < aquarium::Scene::MaxCustomFishNames; ++fi) {
    char key[10];
    snprintf(key, sizeof(key), "fname%d", fi);
    const auto *fn = scene.fishNicknameSlot(unsigned(fi));
    if (fn && fn->active) {
      if (progressStore.putBytes(key, fn, sizeof(*fn)) != sizeof(*fn)) allOk = false;
    } else if (progressStore.isKey(key)) {
      if (!progressStore.remove(key)) allOk = false;
    }
  }
  if (allOk) scene.nicknamesDirty = false;
}

static void flushAllStateNow();

__attribute__((noinline))
static void applyPhoneStudioRemoteCmd(const String &remoteCmd, int remoteId,
                                      bool wroteNewNote, bool restoredBackup, bool syncedPhoneClock) {
  // Apply any queued Phone Studio 3.0 remote showcase command right as we return to the live tank!
  if (remoteCmd == "wonder" && remoteId >= 0 && remoteId < aquarium::WonderKindCount) {
    scene.replayWonder(uint8_t(remoteId));
  } else if (remoteCmd == "fairy") {
    scene.dropFairyTreat(112.0f, 44.0f);
    scene.dropFairyTreat(160.0f, 38.0f);
    scene.dropFairyTreat(208.0f, 46.0f);
  } else if (remoteCmd == "sprinkle") {
    scene.scatterFood(160.0f, 42.0f, 5);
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
      if (progressStore.putUChar("nl_tone", scene.nightlightColorTone()) == 1) {
        scene.nightlightToneDirty = false;
      }
    }
  } else if (remoteCmd == "lotus") {
    scene.bloomLotusNow();
  } else if (remoteCmd == "meteor") {
    scene.spawnShootingStar();
  } else if (remoteCmd == "juke") {
    jukeTrackIdx = uint8_t(remoteId % 6);
    scene.setAmbientMode(aquarium::AmbientMode::Jukebox);
    if (progressReady) {
      progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode()));
      progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
      if (progressStore.putUChar("juke_tr", jukeTrackIdx) == 1) savedJukeTrackIdx = jukeTrackIdx;
    }
    jukeLoaded = false;
  }
  audio.resume(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  if (restoredBackup) {
    lastManualBrightMs = 0;
    hasManualBright = false;
  }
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
}

__attribute__((noinline))
static void performPhoneStudio() {
  pendingPhoneStudio = false;
  restoreActiveCpuClock();
  flushSettingsNvsIfDue(millis(), true);
  Serial.println("aquarium starting on-demand Phone Wireless Studio 6.9");
  while (audioBakerRunning) { feedWdt(); delay(10); }
  waitLcdIdle();
  audio.stop();
  releaseHotSramCaches();
  guide.close();
  struct StudioScratch {
    uint8_t bmpRow[aquarium::W * 3];
    uint8_t bmpHdr[aquarium::BmpHeaderSize];
    uint8_t noteBits[aquarium::Scene::BottleNoteBytes];
    uint8_t nameBits[aquarium::Scene::FishNameBytes];
    uint8_t otaHdr[aquarium::EspImageHeaderSize];
    char otaMd5[34];
    char backupBuf[8192];
    char statusJson[2048];
    char sceneryResp[160];
    char urlBuf[40];
    char hintBuf[48];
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
  char *urlBuf = scratch->urlBuf;
  char *hintBuf = scratch->hintBuf;
  snprintf(urlBuf, sizeof(scratch->urlBuf), "192.168.4.1");
  snprintf(hintBuf, sizeof(scratch->hintBuf), "WIFI: AQUARIUM-28  PW: 12345678");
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
    snprintf(urlBuf, sizeof(scratch->urlBuf), "%s", ip.c_str());
    snprintf(hintBuf, sizeof(scratch->hintBuf), "HTTP://%s", ip.c_str());
  } else {
    WiFi.disconnect(true, false);
  }
  if (usingAp) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("Aquarium-28", "12345678");
    const String ip = WiFi.softAPIP().toString();
    snprintf(urlBuf, sizeof(scratch->urlBuf), "%s", ip.c_str());
    snprintf(hintBuf, sizeof(scratch->hintBuf), "WIFI: AQUARIUM-28  PW:12345678");
  }

  // Heap-allocate WebServer to keep ~300 B off loopTask stack during /photo.bmp?live=1 rendering!
  WebServer *serverPtr = new (std::nothrow) WebServer(80);
  if (!serverPtr) {
    Serial.println("aquarium Phone Studio: WebServer alloc failed");
    free(scratch);
    if (usingAp) WiFi.softAPdisconnect(true);
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    allocHotSramCaches();
    audio.resume(scene.isMuted());
    audio.setVolume(scene.volume());
    audio.setAmbientMode(scene.ambientMode());
    audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
    return;
  }
  WebServer &server = *serverPtr;
  bool wroteNewNote = false;
  bool syncedPhoneClock = false;
  bool restoredBackup = false;
  String remoteCmd;
  int remoteId = 0;
  uint32_t autoExitAtMs = 0;
  uint32_t studioDeadlineMs = millis() + 180000UL;
  auto bumpStudioDeadline = [&]() { studioDeadlineMs = millis() + 180000UL; };
  server.on("/", HTTP_GET, [&]() {
    bumpStudioDeadline();
    server.sendHeader("Content-Encoding", "gzip");
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8",
                  reinterpret_cast<const char *>(aquarium::kPhoneStudioHtmlGz),
                  aquarium::kPhoneStudioHtmlGzSize);
  });
  server.on("/status", HTTP_GET, [&]() {
    const auto pwr = power.status();
    const esp_partition_t *otaRunPart = esp_ota_get_running_partition();
    const char *otaSlotLabel = (otaRunPart && otaRunPart->label[0]) ? otaRunPart->label : "app0";
    uint32_t weekFocus = 0;
    for (int d = 0; d < 7; ++d) weekFocus += scene.focusWeekDayMinutes(d);
    uint32_t inMask = 0u;
    for (unsigned i = 0; i < scene.fishCount(); ++i) {
      if (scene.fish[i].species < aquarium::TotalSpeciesCount) inMask |= (1u << scene.fish[i].species);
    }
    auto escSsid = [](const char *src, char *dst, size_t cap) {
      size_t o = 0;
      for (const char *p = src ? src : ""; *p && o + 2u < cap; ++p) {
        if (*p == '"' || *p == '\\') { if (o + 3u < cap) { dst[o++] = '\\'; dst[o++] = *p; } }
        else if (static_cast<unsigned char>(*p) >= 0x20u) dst[o++] = *p;
      }
      dst[o] = '\0';
    };
    char escWifi1[80], escWifi2[80];
    escSsid(wifiSsid, escWifi1, sizeof(escWifi1));
    escSsid(wifiSsid2, escWifi2, sizeof(escWifi2));
    char starsStr[aquarium::TotalSpeciesCount + 1]{};
    char hatsStr[aquarium::TotalSpeciesCount + 1]{};
    for (unsigned si = 0; si < aquarium::TotalSpeciesCount; ++si) {
      starsStr[si] = char('0' + std::min<unsigned>(3u, scene.affectionStars(si)));
      hatsStr[si] = char('0' + std::min<unsigned>(5u, scene.speciesHat(si)));
    }
    char *js = scratch->statusJson;
    constexpr size_t jsCap = sizeof(scratch->statusJson);
    int pos = snprintf(js, jsCap,
             "{\"fw\":\"%s\",\"cpu\":%lu,\"eco\":%d,\"bright\":%u,\"vol\":%u,\"muted\":%d,\"amb\":%u,\"hasAlarm\":%d,\"hasGreet\":%d,"
             "\"notes\":%u,\"names\":%u,\"gallery\":%u,\"alarm\":\"%02u:%02u\",\"alarmOn\":%d,"
             "\"vbat\":%.2f,\"batPct\":%d,\"usb\":%d,\"temp\":%d,\"tMin\":%d,\"tMax\":%d,\"fps\":%.1f,\"rMs\":%u,\"heap\":%lu,\"psram\":%lu,"
             "\"stMs\":%.1f,\"sbMs\":%.1f,\"fiMs\":%.1f,\"days\":%u,\"meals\":%lu,"
             "\"fsUsed\":%lu,\"fsTot\":%lu,\"hatched\":%u,\"blooms\":%u,\"bgmMask\":%u,\"favSp\":%u,\"weekFocus\":%lu,"
             "\"pm\":%u,\"cm\":%u,\"cu\":%u,\"ar\":%d,\"uh\":%u,\"inMask\":%lu,\"pinMask\":%lu,\"wifi\":\"%s\",\"wifi2\":\"%s\","
             "\"theme\":%u,\"clk\":%u,\"stars\":\"%s\",\"hats\":\"%s\","
             "\"wx\":%u,\"eggOn\":%d,\"eggSp\":%u,\"eggNest\":%u,\"eggPct\":%u,\"babies\":%u,\"fry\":%u,"
             "\"canRb\":%d,\"otaSlot\":\"%s\",\"roster\":[",
             aquarium::FirmwareVersion, static_cast<unsigned long>(currentCpuMhz), pwr.ecoMode ? 1 : 0,
             unsigned(scene.brightness()), unsigned(scene.volume()), scene.isMuted() ? 1 : 0,
             unsigned(scene.ambientMode()), audioStore.hasCustomAlarm() ? 1 : 0, audioStore.hasCustomGreet() ? 1 : 0,
             scene.customBottleNoteCount(), scene.customFishNameCount(),
             unsigned(polaroidGalleryCount), unsigned(scene.alarmHourValue()),
             unsigned(scene.alarmMinuteValue()), scene.isAlarmEnabled() ? 1 : 0,
             double(pwr.voltage), int(pwr.percent), pwr.usbPowered ? 1 : 0,
             int(scene.realTemperatureC()), int(scene.dailyTempMinC()), int(scene.dailyTempMaxC()), double(diagFps),
             unsigned(diagRenderMs), static_cast<unsigned long>(ESP.getFreeHeap() / 1024u),
             static_cast<unsigned long>(ESP.getFreePsram() / 1024u),
             double(diagStepTenths) * 0.1, double(diagSeabedTenths) * 0.1, double(diagFishTenths) * 0.1,
             unsigned(scene.companionDays), (unsigned long)scene.meals,
             (unsigned long)audioStore.usedKb(), (unsigned long)audioStore.totalKb(),
             unsigned(scene.hatchedFryCount()), unsigned(scene.totalBloomsCount()),
             unsigned(audioStore.customBgmMask()), unsigned(scene.favoriteSpecies()),
             (unsigned long)weekFocus, unsigned(scene.propMask()), unsigned(scene.equippedCharms()),
             unsigned(scene.unlockedCharms), scene.dailySceneryRotateEnabled() ? 1 : 0,
             unsigned(scene.unlockedHidden), static_cast<unsigned long>(inMask),
             static_cast<unsigned long>(scene.pinnedMask()), escWifi1, escWifi2,
             static_cast<unsigned>(scene.theme()), static_cast<unsigned>(scene.bigClockStyle()),
             starsStr, hatsStr,
             static_cast<unsigned>(scene.weatherOverride()),
             scene.eggClutchActive() ? 1 : 0,
             unsigned(scene.eggClutchSpecies()),
             static_cast<unsigned>(scene.eggClutchNestKind()),
             unsigned(scene.eggIncubationProgress() * 100.0f + 0.5f),
             unsigned(scene.activeBabies()),
             unsigned(scene.activeHatchlings()),
             Update.canRollBack() ? 1 : 0,
             otaSlotLabel);
    if (pos < 0) pos = 0;
    else if (pos >= int(jsCap) - 3) pos = int(jsCap) - 3;
    for (unsigned i = 0; i < scene.fishCount() && pos < int(jsCap) - 3; ++i) {
      const uint8_t sp = scene.fish[i].species;
      const int n = snprintf(js + pos, jsCap - size_t(pos) - 2u,
               "%s{\"sp\":%u,\"aff\":%u,\"st\":%u,\"pin\":%d,\"hat\":%u}",
               i > 0 ? "," : "", unsigned(sp),
               unsigned(sp < aquarium::TotalSpeciesCount ? scene.affection[sp] : 0),
               unsigned(scene.affectionStars(sp)), scene.isPinned(sp) ? 1 : 0,
               unsigned(scene.speciesHat(sp)));
      if (n <= 0 || pos + n >= int(jsCap) - 3) {
        js[pos] = '\0';
        break;
      }
      pos += n;
    }
    js[pos++] = ']';
    js[pos++] = '}';
    js[pos] = '\0';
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
        bumpStudioDeadline();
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
    bumpStudioDeadline();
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
      if (progressReady && progressStore.putUChar("juke_tr", 0u) == 1) savedJukeTrackIdx = 0u;
    }
    jukeLoaded = false;
    jukeAlarmLoaded = false;
    server.send(200, "text/plain", "CLEARED");
  });
  // v43.4 Phone Studio 6.7 Streaming A/B Wireless OTA (zero big RAM buffers, header-validated before flash erase!)
  bool otaOk = false;
  bool otaStarted = false;
  bool otaFinalOk = false;
  size_t otaExpectedSize = 0;
  size_t otaBytes = 0;
  size_t otaHdrLen = 0;
  float otaLastFrac = 0.0f;
  uint32_t otaLastLcdMs = 0;
  int otaLastLcdPct = -1;
  const char *otaErr = "BAD_HEADER";
  uint32_t otaHoldOverlayUntilMs = 0;
  server.on("/ota", HTTP_POST,
    [&]() {
      if (otaFinalOk) {
        server.sendHeader("Connection", "close");
        server.send(200, "text/plain", "OTA_OK");
        server.client().flush();
        Serial.printf("aquarium OTA success (%u B, md5=%s) -> rebooting!\n",
                      unsigned(otaBytes), scratch->otaMd5[0] ? scratch->otaMd5 : "-");
        Serial.flush();
        for (int d = 0; d < 9; ++d) { feedWdt(); delay(50); }
        ESP.restart();
      } else {
        if (Update.isRunning()) Update.abort();
        otaStarted = false;
        const char *reason = otaErr ? otaErr : "WRITE_ERR";
        if (frame) {
          aquarium::drawOtaProgressOverlay(frame, otaLastFrac, 3, reason);
          LCD_DrawLandscape(frame);
          otaHoldOverlayUntilMs = millis() + 2800UL;
        }
        server.sendHeader("Connection", "close");
        server.send(400, "text/plain", reason);
        Serial.printf("aquarium OTA failed reason=%s written=%u/%u\n",
                      reason, unsigned(otaBytes), unsigned(otaExpectedSize));
        otaErr = "BAD_HEADER";
      }
    },
    [&]() {
      HTTPUpload &up = server.upload();
      if (up.status == UPLOAD_FILE_START) {
        feedWdt();
        studioDeadlineMs = millis() + 180000UL;
        otaOk = false;
        otaStarted = false;
        otaFinalOk = false;
        otaExpectedSize = 0;
        otaBytes = 0;
        otaHdrLen = 0;
        otaLastFrac = 0.0f;
        otaLastLcdMs = 0;
        otaLastLcdPct = -1;
        otaErr = "WRITE_ERR";
        scratch->otaMd5[0] = '\0';
        const auto pwr = power.status();
        if (!pwr.usbPowered && pwr.batteryPresent && pwr.percent >= 0 && pwr.percent < 20) {
          otaErr = "LOW_BAT";
          Serial.printf("aquarium OTA rejected: LOW_BAT (%d%%)\n", int(pwr.percent));
          return;
        }
        const String szStr = server.arg("size");
        const long long parsedSz = szStr.length() > 0 ? atoll(szStr.c_str()) : 0LL;
        if (parsedSz < static_cast<long long>(aquarium::OtaMinImageBytes) ||
            parsedSz > static_cast<long long>(aquarium::OtaMaxImageBytes)) {
          otaErr = "BAD_HEADER";
          Serial.printf("aquarium OTA rejected: bad size=%lld\n", parsedSz);
          return;
        }
        otaExpectedSize = static_cast<size_t>(parsedSz);
        const String md5Str = server.arg("md5");
        if (md5Str.length() > 0) {
          if (!aquarium::isValidMd5Hex(md5Str.c_str())) {
            otaErr = "MD5_FAIL";
            Serial.println("aquarium OTA rejected: invalid md5 format");
            return;
          }
          strncpy(scratch->otaMd5, md5Str.c_str(), 32);
          scratch->otaMd5[32] = '\0';
        }
        while (audioBakerRunning || polaroidBgLoading) { feedWdt(); delay(10); }
        waitLcdIdle();
        if (Update.isRunning()) Update.abort();
        otaOk = true;
        if (frame) {
          aquarium::drawOtaProgressOverlay(frame, 0.0f, 0, "CHECKING S3 HEADER...");
          LCD_DrawLandscape(frame);
        }
        Serial.printf("aquarium OTA stream start size=%u md5=%s\n",
                      unsigned(otaExpectedSize), scratch->otaMd5[0] ? scratch->otaMd5 : "-");
      } else if (up.status == UPLOAD_FILE_WRITE) {
        feedWdt();
        if (!otaOk || up.currentSize == 0) return;
        const uint8_t *chunk = up.buf;
        size_t chunkLen = up.currentSize;
        if (!otaStarted) {
          // Validate full 24-byte ESP32-S3 header BEFORE Update.begin() so wrong files erase ZERO flash sectors!
          const size_t need = aquarium::EspImageHeaderSize - otaHdrLen;
          const size_t take = std::min(need, chunkLen);
          memcpy(scratch->otaHdr + otaHdrLen, chunk, take);
          otaHdrLen += take;
          chunk += take;
          chunkLen -= take;
          if (otaHdrLen < aquarium::EspImageHeaderSize) return;
          if (!aquarium::validateEsp32S3AppHeader(scratch->otaHdr, otaHdrLen, otaExpectedSize)) {
            otaErr = "BAD_HEADER";
            otaOk = false;
            Serial.printf("aquarium OTA rejected: BAD_HEADER magic=0x%02x chip=%u\n",
                          unsigned(scratch->otaHdr[0]),
                          unsigned(uint16_t(scratch->otaHdr[12]) | (uint16_t(scratch->otaHdr[13]) << 8)));
            return;
          }
          if (!Update.begin(otaExpectedSize, U_FLASH)) {
            otaErr = "WRITE_ERR";
            otaOk = false;
            Serial.printf("aquarium OTA Update.begin failed: %s\n", Update.errorString());
            return;
          }
          if (scratch->otaMd5[0] && !Update.setMD5(scratch->otaMd5)) {
            Update.abort();
            otaErr = "MD5_FAIL";
            otaOk = false;
            Serial.println("aquarium OTA Update.setMD5 failed");
            return;
          }
          otaStarted = true;
          if (Update.write(scratch->otaHdr, otaHdrLen) != otaHdrLen) {
            Update.abort();
            otaStarted = false;
            otaErr = "WRITE_ERR";
            otaOk = false;
            Serial.printf("aquarium OTA header write err: %s\n", Update.errorString());
            return;
          }
          otaBytes += otaHdrLen;
        }
        if (chunkLen > 0) {
          if (otaBytes + chunkLen > otaExpectedSize) {
            Update.abort();
            otaStarted = false;
            otaErr = "WRITE_ERR";
            otaOk = false;
            Serial.printf("aquarium OTA overflow %u > %u\n",
                          unsigned(otaBytes + chunkLen), unsigned(otaExpectedSize));
            return;
          }
          if (Update.write(const_cast<uint8_t *>(chunk), chunkLen) != chunkLen) {
            Update.abort();
            otaStarted = false;
            otaErr = "WRITE_ERR";
            otaOk = false;
            Serial.printf("aquarium OTA write err at %u: %s\n",
                          unsigned(otaBytes), Update.errorString());
            return;
          }
          otaBytes += chunkLen;
        }
        const float frac = otaExpectedSize > 0 ? std::min(1.0f, float(otaBytes) / float(otaExpectedSize)) : 0.0f;
        otaLastFrac = frac;
        const uint32_t nowMs = millis();
        const int pctNow = int(frac * 100.0f + 0.5f);
        if (frame && (otaLastLcdMs == 0 || (nowMs - otaLastLcdMs >= 120UL) ||
                      (pctNow - otaLastLcdPct >= 3 && nowMs - otaLastLcdMs >= 60UL))) {
          otaLastLcdMs = nowMs;
          otaLastLcdPct = pctNow;
          char det[40];
          snprintf(det, sizeof(det), "%u / %u KB",
                   unsigned(otaBytes / 1024u), unsigned(otaExpectedSize / 1024u));
          aquarium::drawOtaProgressOverlay(frame, frac, 0, det);
          LCD_DrawLandscape(frame);
        }
      } else if (up.status == UPLOAD_FILE_END) {
        feedWdt();
        if (!otaOk || !otaStarted) {
          if (otaOk && !otaStarted) {
            otaErr = "BAD_HEADER";
            otaOk = false;
          }
          if (Update.isRunning()) Update.abort();
          otaStarted = false;
          return;
        }
        if (frame) {
          aquarium::drawOtaProgressOverlay(frame, 1.0f, 1, "VERIFYING MD5 & FLASH");
          LCD_DrawLandscape(frame);
        }
        feedWdt();
        if (Update.end(false)) {
          otaStarted = false;
          otaFinalOk = true;
          flushAllStateNow();
          if (progressReady) {
            progressStore.putUChar("ota_pend", 1u);
            progressStore.putUChar("ota_tries", 0u);
          }
          if (frame) {
            aquarium::drawOtaProgressOverlay(frame, 1.0f, 2, "DONE - REBOOTING...");
            LCD_DrawLandscape(frame);
          }
        } else {
          const uint8_t errCode = Update.getError();
          otaErr = (errCode == UPDATE_ERROR_MD5) ? "MD5_FAIL" : "WRITE_ERR";
          Serial.printf("aquarium OTA Update.end failed err=%u (%s) written=%u/%u\n",
                        unsigned(errCode), Update.errorString(),
                        unsigned(otaBytes), unsigned(otaExpectedSize));
          Update.abort();
          otaStarted = false;
          otaOk = false;
        }
      } else if (up.status == UPLOAD_FILE_ABORTED) {
        if (Update.isRunning()) Update.abort();
        otaStarted = false;
        otaOk = false;
        otaFinalOk = false;
        otaErr = "WRITE_ERR";
        Serial.printf("aquarium OTA upload aborted at %u/%u B\n",
                      unsigned(otaBytes), unsigned(otaExpectedSize));
        if (frame) {
          aquarium::drawOtaProgressOverlay(frame, otaLastFrac, 3, "UPLOAD ABORTED");
          LCD_DrawLandscape(frame);
          otaHoldOverlayUntilMs = millis() + 2800UL;
        }
      }
    });
  server.on("/ota_rollback", HTTP_POST, [&]() {
    bumpStudioDeadline();
    if (Update.canRollBack()) {
      flushAllStateNow();
      if (progressReady) {
        progressStore.putUChar("ota_pend", 0u);
        progressStore.putUChar("ota_tries", 0u);
      }
      if (Update.rollBack()) {
        if (frame) {
          aquarium::drawOtaProgressOverlay(frame, 1.0f, 2, "ROLLING BACK...");
          LCD_DrawLandscape(frame);
        }
        server.sendHeader("Connection", "close");
        server.send(200, "text/plain", "ROLLBACK_OK");
        server.client().flush();
        Serial.println("aquarium OTA manual rollback -> rebooting!");
        Serial.flush();
        for (int d = 0; d < 8; ++d) { feedWdt(); delay(50); }
        ESP.restart();
      } else {
        server.send(500, "text/plain", "ROLLBACK_ERR");
      }
    } else {
      server.send(400, "text/plain", "NO_BACKUP");
    }
  });
  server.on("/controls", HTTP_POST, [&]() {
    bumpStudioDeadline();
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
    }
    if (server.hasArg("amb")) {
      const int a = server.arg("amb").toInt();
      if (a >= 0 && a <= 5) {
        scene.setAmbientMode(static_cast<aquarium::AmbientMode>(a));
        if (progressReady) {
          progressStore.putUChar("amb_mode", uint8_t(a));
          progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
        }
      }
    }
    if (server.hasArg("wx")) {
      const int w = server.arg("wx").toInt();
      if (w >= 0 && w < int(aquarium::WeatherOverrideCount)) {
        scene.setWeatherOverride(static_cast<aquarium::WeatherOverride>(w), false);
        if (progressReady) progressStore.putUChar("wx_mode", uint8_t(w));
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
    bumpStudioDeadline();
    const int yy = server.arg("y").toInt();
    const int mo = server.arg("mo").toInt();
    const int dd = server.arg("d").toInt();
    const int hh = server.arg("h").toInt();
    const int mi = server.arg("mi").toInt();
    const int ss = server.arg("s").toInt();
    if (aquarium::isValidCivilDate(uint16_t(yy), uint8_t(mo), uint8_t(dd)) &&
        hh >= 0 && hh <= 23 && mi >= 0 && mi <= 59 && ss >= 0 && ss <= 59) {
      const bool wasUncal = (rtcMinutes < 0);
      writeRtcDateTime(uint16_t(yy), uint8_t(mo), uint8_t(dd), uint8_t(hh), uint8_t(mi), uint8_t(ss));
      rtcDate = {uint16_t(yy), uint8_t(mo), uint8_t(dd)};
      rtcMinutes = hh * 60 + mi;
      savedLastClockMin = rtcMinutes;
      lastClockMs = millis();
      bootSyncSucceededTime = true;
      setSysClockAnchor(uint16_t(yy), uint8_t(mo), uint8_t(dd), uint8_t(hh), uint8_t(mi), uint8_t(ss));
      if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
      scene.applyCalendarDate(rtcDate);
      audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
      scene.applyClockMinutes(rtcMinutes, wasUncal);
      audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
      audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
      syncedPhoneClock = true;
      server.send(200, "text/plain", "SYNCED");
      Serial.printf("aquarium phone synced clock %04d-%02d-%02d %02d:%02d:%02d\n", yy, mo, dd, hh, mi, ss);
    } else {
      server.send(400, "text/plain", "bad time");
    }
  });
  server.on("/alarm", HTTP_POST, [&]() {
    bumpStudioDeadline();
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
    bumpStudioDeadline();
    // Unified Phone Studio 6.9 /remote handler:
    // (A) Immediate live aquarium remote controls (act=feed|theme|clock|wonder|exit&v=N)
    // (B) Queued showcase / auto-exit remote commands (cmd=...&id=N&exit=0|1)
    if (server.hasArg("act")) {
      const String act = server.arg("act");
      const int val = server.arg("v").toInt();
      if (act == "exit") {
        autoExitAtMs = millis() + 260;
        server.send(200, "text/plain", "EXIT_OK");
        Serial.println("aquarium phone remote exit studio");
      } else if (act == "feed") {
        int dropped = 0;
        for (int k = 0; k < 4; ++k) {
          if (scene.feed(74.0f + float(k) * 56.0f, 28.0f + float(k & 1) * 7.0f)) ++dropped;
        }
        server.send(200, "text/plain", dropped > 0 ? "FED_OK" : "FED_FULL");
        Serial.printf("aquarium phone remote feed dropped=%d\n", dropped);
      } else if (act == "theme" && val >= 0 && val < aquarium::TankThemeCount) {
        scene.setTheme(static_cast<aquarium::TankTheme>(val));
        audio.setTheme(scene.theme());
        if (progressReady) {
          progressStore.putUChar("theme", uint8_t(val));
          progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
        }
        server.send(200, "text/plain", "THEME_OK");
        Serial.printf("aquarium phone remote theme=%d\n", val);
      } else if (act == "clock" && val >= 0 && val < 4) {
        scene.setBigClockStyle(static_cast<aquarium::BigClockStyle>(val));
        if (progressReady) progressStore.putUChar("clock_sty", uint8_t(val));
        server.send(200, "text/plain", "CLOCK_OK");
        Serial.printf("aquarium phone remote clock=%d\n", val);
      } else if (act == "wonder" && val >= 0 && val < 6) {
        static constexpr aquarium::WonderType kRemoteWonders[6] = {
          aquarium::WonderType::Whale,
          aquarium::WonderType::Manta,
          aquarium::WonderType::RainRainbow,
          aquarium::WonderType::BlueTears,
          aquarium::WonderType::MoonJellies,
          aquarium::WonderType::Submarine,
        };
        const bool ok = scene.spawnWonder(kRemoteWonders[val]);
        server.send(200, "text/plain", ok ? "WONDER_OK" : "WONDER_BUSY");
        Serial.printf("aquarium phone remote wonder=%d ok=%d\n", val, ok ? 1 : 0);
      } else {
        server.send(400, "text/plain", "BAD_REMOTE");
      }
      return;
    }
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
    bumpStudioDeadline();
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
                    scene.isUnlocked(unsigned(sp)) &&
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
    bumpStudioDeadline();
    scene.clearFishNicknames();
    saveFishNicknamesNow();
    server.send(200, "text/plain", "CLEARED");
  });
  server.on("/backup.json", HTTP_GET, [&]() {
    bumpStudioDeadline();
    const size_t n = aquarium::encodeBackupJson(scene, scratch->backupBuf, sizeof(scratch->backupBuf));
    if (n == 0) { server.send(500, "text/plain", "encode err"); return; }
    server.send(200, "application/json", scratch->backupBuf);
  });
  server.on("/restore", HTTP_POST, [&]() {
    bumpStudioDeadline();
    const String body = server.arg("json");
    if (body.length() >= 40 && aquarium::restoreBackupJson(scene, body.c_str())) {
      restoredBackup = true;
      prevUnlockedHidden = scene.unlockedHidden;
      pendingDiscoverySpecies = -1;
      flushAllStateNow();
      server.send(200, "text/plain", "RESTORED");
      Serial.println("aquarium phone restored full backup JSON!");
    } else {
      server.send(400, "text/plain", "invalid backup");
    }
  });
  server.on("/fish_roster", HTTP_POST, [&]() {
    bumpStudioDeadline();
    const int sp = server.arg("sp").toInt();
    const String act = server.arg("act");
    if (sp < 0 || sp >= aquarium::TotalSpeciesCount) { server.send(400, "text/plain", "BAD_SP"); return; }
    if (!scene.isUnlocked(unsigned(sp))) { server.send(400, "text/plain", "LOCKED"); return; }
    bool ok = false;
    const char *errCode = "ERR";
    if (act == "toggle") {
      const bool wasIn = scene.isInTank(unsigned(sp));
      ok = scene.toggleSpeciesInTank(unsigned(sp));
      if (!ok) errCode = wasIn ? "LAST_FISH" : "FULL";
    } else if (act == "pin") {
      ok = scene.togglePinned(unsigned(sp));
      if (!ok) errCode = "PIN_ERR";
    }
    if (!ok) { server.send(400, "text/plain", errCode); return; }
    if (progressReady) {
      if (scene.collectionDirty) {
        aquarium::CollectionRecord colRec{};
        aquarium::encodeCollection(scene, colRec);
        if (progressStore.putBytes("collection", colRec, sizeof(colRec)) == sizeof(colRec)) scene.collectionDirty = false;
      }
      if (scene.pinnedDirty) {
        if (progressStore.putUInt("pinned_mask", scene.pinnedMask()) == sizeof(uint32_t)) scene.pinnedDirty = false;
      }
    }
    uint32_t inMask = 0u;
    for (unsigned i = 0; i < scene.fishCount(); ++i) {
      if (scene.fish[i].species < aquarium::TotalSpeciesCount) inMask |= (1u << scene.fish[i].species);
    }
    snprintf(scratch->sceneryResp, sizeof(scratch->sceneryResp),
             "{\"ok\":1,\"in\":%d,\"cnt\":%u,\"inMask\":%lu,\"pinMask\":%lu}",
             scene.isInTank(unsigned(sp)) ? 1 : 0, scene.fishCount(),
             static_cast<unsigned long>(inMask), static_cast<unsigned long>(scene.pinnedMask()));
    server.send(200, "application/json", scratch->sceneryResp);
    Serial.printf("aquarium phone roster act=%s sp=%d cnt=%u\n", act.c_str(), sp, scene.fishCount());
  });
  server.on("/wifi", HTTP_POST, [&]() {
    bumpStudioDeadline();
    String newSsid = server.arg("ssid");
    String newPass = server.arg("pass");
    newSsid.trim();
    if (newSsid.length() == 0 || newSsid.length() > 32 || newPass.length() > 63) {
      server.send(400, "text/plain", "BAD_WIFI");
      return;
    }
    aquarium::rotateDualWifiCredentials(wifiSsid, sizeof(wifiSsid), wifiPass, sizeof(wifiPass),
                                        wifiSsid2, wifiPass2, newSsid.c_str(), newPass.c_str());
    if (progressReady) {
      progressStore.putString("wifi_ssid", wifiSsid);
      progressStore.putString("wifi_pass", wifiPass);
      progressStore.putString("wifi_ssid2", wifiSsid2);
      progressStore.putString("wifi_pass2", wifiPass2);
    }
    scene.setNetworkInfo(wifiSsid, -1);
    pendingNetSync = true;
    netSyncInteractive = true;
    server.send(200, "text/plain", "WIFI_OK");
    Serial.printf("aquarium phone studio saved wifi ssid=%s bak=%s\n", wifiSsid, wifiSsid2[0] ? wifiSsid2 : "-");
  });
  server.on("/hat", HTTP_POST, [&]() {
    bumpStudioDeadline();
    const int sp = server.arg("sp").toInt();
    const int style = server.arg("style").toInt();
    if (sp >= 0 && sp < aquarium::TotalSpeciesCount &&
        scene.isUnlocked(unsigned(sp)) &&
        style >= 0 && style < int(aquarium::Scene::HatStyleCount) &&
        scene.affectionStars(unsigned(sp)) >= 3) {
      scene.setSpeciesHat(unsigned(sp), uint8_t(style));
      saveHatsNow();
      server.send(200, "text/plain", "OK");
      Serial.printf("aquarium phone set hat sp=%d style=%d\n", sp, style);
    } else {
      server.send(400, "text/plain", "invalid hat");
    }
  });
  server.on("/scenery", HTTP_POST, [&]() {
    bumpStudioDeadline();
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
      snprintf(scratch->sceneryResp, sizeof(scratch->sceneryResp), "{\"pm\":%u,\"cm\":%u,\"cu\":%u,\"ar\":%d}",
               unsigned(scene.propMask()), unsigned(scene.equippedCharms()),
               unsigned(scene.unlockedCharms), scene.dailySceneryRotateEnabled() ? 1 : 0);
      server.send(200, "application/json", scratch->sceneryResp);
      Serial.printf("aquarium phone scenery act=%s id=%d pm=0x%02x cm=0x%x ar=%d\n",
                    act.c_str(), id, unsigned(scene.propMask()), unsigned(scene.equippedCharms()),
                    scene.dailySceneryRotateEnabled() ? 1 : 0);
    } else {
      server.send(400, "text/plain", "invalid scenery");
    }
  });
  server.on("/photo.bmp", HTTP_GET, [&]() {
    bumpStudioDeadline();
    const uint16_t *src = nullptr;
    if (server.hasArg("live") && presentFrame) {
      waitLcdIdle();
      scene.draw(presentFrame, false, true);
      src = presentFrame;
    } else if (server.hasArg("slot")) {
      src = getPolaroidSlot(server.arg("slot").toInt());
    }
    if (!src) src = getPolaroidSlot(0);
    if (!src) src = frame;
    if (!src) { server.send(503, "text/plain", "no frame"); return; }
    aquarium::encodeBmpHeader24(scratch->bmpHdr, aquarium::W, aquarium::H);
    const size_t totalLen = aquarium::BmpHeaderSize + size_t(aquarium::W * 3) * size_t(aquarium::H);
    server.setContentLength(totalLen);
    server.send(200, "image/bmp", "");
    WiFiClient client = server.client();
    client.write(scratch->bmpHdr, aquarium::BmpHeaderSize);
    for (int y = 0; y < aquarium::H && client.connected(); ++y) {
      aquarium::encodeRgb565RowToBgr24(src + y * aquarium::W, scratch->bmpRow, aquarium::W);
      client.write(scratch->bmpRow, aquarium::W * 3);
      if ((y & 15) == 15) yield();
    }
  });
  server.on("/note", HTTP_POST, [&]() {
    bumpStudioDeadline();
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
    bumpStudioDeadline();
    scene.clearCustomBottleNotes();
    saveBottleNotesNow();
    server.send(200, "text/plain", "CLEARED");
  });
  server.begin();
  Serial.printf("aquarium Phone Studio 6.9 live at http://%s (ap=%d gallery=%u)\n",
                urlBuf, usingAp, unsigned(polaroidGalleryCount));

  const uint32_t startMs = millis();
  studioDeadlineMs = startMs + 180000UL;
  uint32_t lastDrawMs = 0;
  float anim = scene.time;
  while (int32_t(millis() - studioDeadlineMs) < 0) {
    feedWdt();
    server.handleClient();
    const uint32_t now = millis();
    if (autoExitAtMs && int32_t(now - autoExitAtMs) >= 0) break;
    if (otaHoldOverlayUntilMs && int32_t(now - otaHoldOverlayUntilMs) >= 0) {
      otaHoldOverlayUntilMs = 0;
    }
    if (frame && !otaHoldOverlayUntilMs && (lastDrawMs == 0 || now - lastDrawMs >= 85)) {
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
  if (Update.isRunning()) Update.abort();
  server.stop();
  delete serverPtr;
  free(scratch);
  if (usingAp) WiFi.softAPdisconnect(true);
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF); // Back to strict 0 Wi-Fi standby power!
  allocHotSramCaches();
  applyPhoneStudioRemoteCmd(remoteCmd, remoteId, wroteNewNote, restoredBackup, syncedPhoneClock);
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

__attribute__((noinline))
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
    progressStore.remove("focus_7d");
    progressStore.remove("scenery");
    progressStore.remove("eco_preset");
  }
  // Construct directly in global BSS storage via placement-new to avoid pinning a ~5.5 KB temporary Scene on stack!
  new (&scene) aquarium::Scene(esp_random());
  if (bgCache) scene.setBackgroundCache(bgCache);
  if (propSpriteBuf) scene.setPropSpriteCache(propSpriteBuf, aquarium::Scene::propSpriteCachePixels());
  if (hotPropSramBuf) scene.setHotPropSramCache(hotPropSramBuf, aquarium::Scene::hotPropSramPixels());
  loadProgress();
  if (scene.theme() != aquarium::TankTheme::Sunlit) {
    scene.setEcoPresetState(aquarium::EcoPreset::Custom);
  }
  updateDaylight(true);
  guide.close();
  guide.setPage(0);
  savedGuidePage = 0;
  guidePageDirty = false;
  settingsNvsMask = 0u;
  prevUnlockedHidden = scene.unlockedHidden;
  pendingDiscoverySpecies = -1;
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
  scene.hatsDirty = false;
  scene.bottleNotesDirty = false;
  scene.nicknamesDirty = false;
  scene.badgesDirty = false;
  scene.ecoDirty = false;
  scene.nightlightToneDirty = false;
  scene.focusWeekDirty = false;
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

__attribute__((noinline))
static void pollImuCalibration() {
  int command = -1;
  while (Serial.available()) {
    const int ch = Serial.read();
    if (ch == '\r' || ch == '\n') continue;
    command = ch;
    break;
  }
  if (command < 0) return;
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
        aquarium::isValidCivilDate(uint16_t(yy), uint8_t(mo), uint8_t(dd)) &&
        hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59) {
      const bool wasUncal = (rtcMinutes < 0);
      const bool ok = writeRtcDateTime(uint16_t(yy), uint8_t(mo), uint8_t(dd), uint8_t(hh), uint8_t(mm), 0);
      rtcDate = {uint16_t(yy), uint8_t(mo), uint8_t(dd)};
      rtcMinutes = hh * 60 + mm;
      savedLastClockMin = rtcMinutes;
      lastClockMs = millis();
      bootSyncSucceededTime = true;
      setSysClockAnchor(uint16_t(yy), uint8_t(mo), uint8_t(dd), uint8_t(hh), uint8_t(mm), 0);
      if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
      scene.applyCalendarDate(rtcDate);
      audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
      scene.applyClockMinutes(rtcMinutes, wasUncal);
      audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
      audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
      Serial.printf("rtc date synced %04d-%02d-%02d %02d:%02d ok=%d days=%u quiet=%d\n",
                    yy, mo, dd, hh, mm, ok, unsigned(scene.companionDays), scene.isQuiet());
    } else if (sscanf(buf, "%d:%d", &hh, &mm) == 2 && hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59) {
      const bool wasUncal = (rtcMinutes < 0);
      const bool ok = writeRtcDateTime(rtcDate.year, rtcDate.month, rtcDate.day, uint8_t(hh), uint8_t(mm), 0);
      rtcMinutes = hh * 60 + mm;
      savedLastClockMin = rtcMinutes;
      lastClockMs = millis();
      if (rtcDate.valid()) setSysClockAnchor(rtcDate.year, rtcDate.month, rtcDate.day, uint8_t(hh), uint8_t(mm), 0);
      if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
      scene.applyClockMinutes(rtcMinutes, wasUncal);
      audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
      audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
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
  if (command == 'B' || command == 'b') {
    profNextFrame = true;
    return;
  }
  if (command == 'L' || command == 'l') {
    if (hasPrevBootTrace) printBootTraceLine("prev_boot", prevBootTrace);
    else Serial.println("aquarium prev_boot none");
    printBootTraceLine("cur_boot", curBootTrace);
    return;
  }
  if (command == '!') {
    // v43.6 Safe Soft Download-Boot Magic Command ("!AQUA_BOOT_DL\n") for zero-unplug Web Flasher handshake!
    char buf[20]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 160) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    if (strcmp(buf, "AQUA_BOOT_DL") == 0) {
      const uint32_t nowMs = millis();
      if (bgNetSyncRunning) cancelAndWaitBgNetSync(500);
      flushSettingsNvsIfDue(nowMs, true);
      saveProgressIfDue(nowMs, true);
      audio.setMuted(true);
      audio.setVolume(0);
      audio.stop();
      waitLcdIdle();
      Serial.println("AQUA_BOOT_DL_ACK");
      Serial.flush();
      delay(40);
      REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
      esp_restart();
    }
    return;
  }
  if (command == 'Q' || command == 'q') {
    // v24.0 Instant PC Companion Hardware & Ecosystem Telemetry Query ("Q")
    const auto pwr = power.status();
    Serial.printf(
        "aquarium status {\"fw\":\"%s\",\"fps\":%.1f,\"cpu\":%lu,\"vbat\":%.2f,\"pct\":%d,\"usb\":%d,\"eco\":%d,"
        "\"bright\":%u,\"vol\":%u,\"muted\":%d,\"amb\":%u,\"temp\":%d,\"days\":%u,\"meals\":%lu,\"fish\":%u,"
        "\"heap\":%u,\"psram\":%u}\n",
        aquarium::FirmwareVersion, double(diagFps), static_cast<unsigned long>(currentCpuMhz), double(pwr.voltage), int(pwr.percent),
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
      feedWdt();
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
  bool gotHwClock = false;
  if (readOk) {
    const int m = aquarium::clockMinutes(dt[0], dt[1], dt[2]);
    const auto d = aquarium::decodeRtcDate(dt[3], dt[5], dt[6]);
    if (d.valid()) rtcDate = d;
    if (m >= 0) {
      rtcMinutes = m;
      gotHwClock = true;
      const uint8_t sec = static_cast<uint8_t>(((dt[0] & 0x70) >> 4) * 10 + (dt[0] & 0x0f));
      if (rtcDate.valid() && sec <= 59) {
        setSysClockAnchor(rtcDate.year, rtcDate.month, rtcDate.day,
                          static_cast<uint8_t>(m / 60), static_cast<uint8_t>(m % 60), sec);
      }
    }
  }
  if (!gotHwClock) {
    if (sysClockValid) {
      // Software fallback clock keeps synced Wi-Fi time advancing cleanly even if RTC coin cell/I2C glitches!
      const int64_t nowLocalSec = sysLocalEpochBase + static_cast<int64_t>((millis() - sysLocalEpochMs) / 1000UL);
      uint16_t yy = 0; uint8_t mo = 0, dd = 0, hh = 0, mm = 0, ss = 0;
      if (aquarium::civilFromUnixEpoch(nowLocalSec, yy, mo, dd, hh, mm, ss)) {
        rtcDate = {yy, mo, dd};
        rtcMinutes = int(hh) * 60 + int(mm);
      }
    } else if (initialSync) {
      rtcMinutes = -1;
      rtcDate = {};
    }
  }
  scene.applyCalendarDate(rtcDate);
  audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
  scene.applyClockMinutes(rtcMinutes, initialSync);
  audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
  if (initialSync) scene.triggerDailyGreeting();
  lastClockMs = millis();
}

static void flushAllStateNow() {
  if (!progressReady) return;
  aquarium::ProgressRecord record;
  aquarium::encodeProgress(scene, record);
  if (progressStore.putBytes("progress", record, sizeof(record)) == sizeof(record)) {
    progressDirty = false;
  }
  aquarium::CollectionRecord collection;
  aquarium::encodeCollection(scene, collection);
  if (progressStore.putBytes("collection", collection, sizeof(collection)) == sizeof(collection)) {
    scene.collectionDirty = false;
  }
  aquarium::WonderRecord wrec;
  aquarium::encodeWonders(scene, wrec);
  if (progressStore.putBytes("wonders", wrec, sizeof(wrec)) == sizeof(wrec)) {
    scene.wonderDirty = false;
  }
  aquarium::StatsRecord srec;
  aquarium::encodeStats(scene, srec);
  {
    const bool sOk = progressStore.putBytes("stats", srec, sizeof(srec)) == sizeof(srec);
    const bool mOk = progressStore.putUInt("f_tot_m", scene.totalFocusMinutes) == sizeof(uint32_t);
    const bool cOk = progressStore.putUShort("f_tod_c", scene.todayFocusCount) == sizeof(uint16_t);
    const bool dOk = progressStore.putUInt("f_tod_d", scene.todayFocusDate) == sizeof(uint32_t);
    recordedMeals = scene.meals;
    if (sOk && mOk && cOk && dOk) scene.statsDirty = false;
  }
  aquarium::LayoutRecord lrec;
  aquarium::encodeLayout(scene, lrec);
  {
    const bool lOk = progressStore.putBytes("layout", lrec, sizeof(lrec)) == sizeof(lrec);
    const bool cOk = progressStore.putShort("chest_x", static_cast<int16_t>(scene.chestPositionX() + 0.5f)) == sizeof(int16_t);
    const bool aOk = progressStore.putShort("air_x", static_cast<int16_t>(scene.airStonePositionX() + 0.5f)) == sizeof(int16_t);
    const bool mOk = progressStore.putUChar("air_m", scene.airStoneLevel()) == 1;
    if (lOk && cOk && aOk && mOk) scene.layoutDirty = false;
  }
  if (progressStore.putUInt("pinned_mask", scene.pinnedMask()) == sizeof(uint32_t)) {
    scene.pinnedDirty = false;
  }
  {
    const bool dOk = progressStore.putUInt("dg_date", scene.dailyGoalDate()) == sizeof(uint32_t);
    const bool mOk = progressStore.putUChar("dg_mask", scene.dailyGoalMask()) == 1;
    if (dOk && mOk) scene.dailyGoalsDirty = false;
  }
  saveHatsNow();
  {
    const bool bOk = progressStore.putUChar("badges_m", scene.milestoneBadgesMask()) == 1;
    const bool wOk = progressStore.putUShort("wishes_c", scene.starWishCount()) == sizeof(uint16_t);
    if (bOk && wOk) scene.badgesDirty = false;
  }
  aquarium::EcoRecord erec{};
  aquarium::encodeEco(scene, erec);
  if (progressStore.putBytes("eco_v1", erec, sizeof(erec)) == sizeof(erec)) {
    scene.ecoDirty = false;
  }
  if (progressStore.putUChar("nl_tone", scene.nightlightColorTone()) == 1) {
    scene.nightlightToneDirty = false;
  }
  aquarium::FocusWeekRecord fwRec{};
  aquarium::encodeFocusWeek(scene, fwRec);
  if (progressStore.putBytes("focus_7d", fwRec, sizeof(fwRec)) == sizeof(fwRec)) {
    scene.focusWeekDirty = false;
  }
  aquarium::SceneryStateRecord scnRec{};
  aquarium::encodeSceneryState(scene, scnRec);
  if (progressStore.putBytes("scenery", scnRec, sizeof(scnRec)) == sizeof(scnRec)) {
    scene.sceneryDirty = false;
  }
  if (progressStore.putUChar("juke_tr", jukeTrackIdx) == 1) {
    savedJukeTrackIdx = jukeTrackIdx;
  }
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
  progressStore.putUChar("auto_sleep", scene.autoSleepMinutes());
  progressStore.putUChar("theme", static_cast<uint8_t>(scene.theme()));
  progressStore.putUChar("wx_mode", static_cast<uint8_t>(scene.weatherOverride()));
  progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset()));
  if (scene.lastFedDate() >= 20240101u) {
    if (progressStore.putUInt("last_fed_d", scene.lastFedDate()) == sizeof(uint32_t)) {
      scene.lastFedDirty = false;
    }
  }
  if (scene.lastPearlDate() >= 20240101u) {
    if (progressStore.putUInt("last_pearl_d", scene.lastPearlDate()) == sizeof(uint32_t)) {
      scene.lastPearlDirty = false;
    }
  }
  if (scene.digestDate() >= 20240101u && scene.digestMinutes() >= 0) {
    const bool dOk = progressStore.putUInt("dig_d", scene.digestDate()) == sizeof(uint32_t);
    const bool mOk = progressStore.putShort("dig_m", scene.digestMinutes()) == sizeof(int16_t);
    if (dOk && mOk) scene.digestStampDirty = false;
  }
  progressStore.putUChar("day_bright", scene.dayBrightnessValue());
  progressStore.putUChar("night_bright", scene.nightBrightnessValue());
  if (progressStore.putUInt("guide_page", guide.page()) == sizeof(uint32_t)) {
    savedGuidePage = guide.page();
    guidePageDirty = false;
  }
  if (rtcMinutes >= 0) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
  settingsNvsMask = 0u;
  Serial.println("aquarium state & settings saved for shutdown");
}

__attribute__((noinline))
static void executeSafeShutdown(const char *reason, bool silent = false) {
  Serial.printf("aquarium safe shutdown triggered reason=%s silent=%d\n", reason, silent ? 1 : 0);
  bootFadeActive = false;
  feedWdt();
  if (bgNetSyncRunning) cancelAndWaitBgNetSync(1500);
  feedWdt();
  waitLcdIdle();
  // 1. Immediately persist aquarium state & system settings.
  flushAllStateNow();
  feedWdt();
  // 2. Play cozy goodnight lullaby & cute shutdown animation (skipped during silent ScreenOff low-battery save!).
  if (!silent) {
    const bool wasSleeping = power.currentMode() == aquarium::PowerMode::ScreenOff;
    if (wasSleeping) LCD_Sleep(false);
    // Fade smoothly from actual current display brightness so night/auto-dim never flashes brighter before sleep!
    const float startBright = wasSleeping
        ? std::max(22.0f, float(scene.brightness()))
        : (smoothBrightness > 1.0f ? smoothBrightness : float(scene.brightness()));
    if (!scene.isMuted() && scene.volume() > 0) {
      audio.resume(false);
      audio.setVolume(scene.volume());
      audio.play(aquarium::SoundEvent::Shutdown);
    }
    if (frame) {
      const uint8_t sleepSp = aquarium::pickShutdownSpecies(&scene, esp_random() ^ millis());
      Serial.printf("aquarium goodnight companion species=%u\n", unsigned(sleepSp));
      constexpr int AnimFrames = 48; // ~1.6s smooth goodnight animation
      for (int f = 0; f < AnimFrames; ++f) {
        feedWdt();
        const float prog = float(f) / float(AnimFrames - 1);
        aquarium::drawShutdownAnimation(frame, prog, scene.time + f * 0.033f, &scene, int8_t(sleepSp));
        LCD_DrawLandscape(frame);
        const float bl = prog > 0.60f
            ? startBright * (1.0f - (prog - 0.60f) / 0.40f)
            : startBright;
        Set_Backlight_Fine(bl);
        delay(33);
      }
    }
  }
  // 3. Stop audio, turn off backlight, wait briefly if background Wi-Fi is still shutting down, & sleep LCD.
  feedWdt();
  audio.stop();
  Set_Backlight_Fine(0.0f);
  smoothBrightness = 0.0f;
  appliedBrightness = 0;
  appliedDuty10 = 0;
  cancelAndWaitBgNetSync(1500);
  feedWdt();
  LCD_Sleep(true);
  // 4. Release BAT_Control (GPIO7=LOW). Cuts power on pure battery; enters UsbStandby on USB!
  Serial.println("aquarium releasing BAT_Control=LOW (pure battery cuts power; USB enters standby)");
  Serial.flush();
  screenOffSinceMs = millis();
  power.releasePowerHold(&feedWdt);
  Serial.println("aquarium still powered -> USB standby (press Key_BAT to wake)");
}

void setup() {
  // v43.6 Always clear RTC force-download bit on normal firmware boot (belt-and-suspenders safety!)
  REG_CLR_BIT(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
  const uint32_t bootT0 = millis();
  // CRITICAL: Latch BAT_Control (GPIO7=HIGH) immediately on boot before anything else runs,
  // so releasing Key_BAT on pure battery power never drops VCC during startup.
  power.latchEarly();
  // Keep LCD backlight completely dark until ALL hardware & Frame 1 are ready (zero static freeze!).
  digitalWrite(LCD_Backlight_PIN, LOW);
  pinMode(LCD_Backlight_PIN, OUTPUT);
  digitalWrite(LCD_Backlight_PIN, LOW);
  // Start touch controller hardware reset early so its 100ms LOW + 500ms HIGH recovery overlaps LCD_Init()!
  TOUCH2_BeginReset();
  Serial.begin(115200);
  power.begin();
  // v43.4 A/B Safe-Boot Auto-Rollback Guard (runs BEFORE scene/LCD/FFat init so even early boot faults roll back!)
  progressReady = progressStore.begin("aquarium", false);
  if (progressReady && progressStore.getUChar("ota_pend", 0) == 1u) {
    const uint8_t otaTries = progressStore.getUChar("ota_tries", 0);
    if (otaTries >= 2u) {
      Serial.printf("aquarium OTA auto-rollback triggered! (tries=%u)\n", unsigned(otaTries));
      Serial.flush();
      progressStore.putUChar("ota_pend", 0u);
      progressStore.putUChar("ota_tries", 0u);
      if (Update.canRollBack()) {
        const bool rbOk = Update.rollBack();
        Serial.printf("aquarium OTA rollBack=%d -> restarting\n", rbOk ? 1 : 0);
        Serial.flush();
        delay(80);
        ESP.restart();
      } else {
        Serial.println("aquarium OTA rollback skipped: no bootable backup slot");
      }
    } else {
      progressStore.putUChar("ota_tries", uint8_t(otaTries + 1u));
      otaConfirmPending = true;
      Serial.printf("aquarium OTA pending confirmation (attempt %u/2)\n", unsigned(otaTries + 1u));
    }
  }
  // Construct directly in global BSS storage via placement-new to avoid pinning a ~5.5 KB temporary Scene on setup()'s stack!
  new (&scene) aquarium::Scene(esp_random());
  const bool restored = loadProgress();
  // Prefer 32-byte aligned fast zero-wait internal SRAM for the 153 KB framebuffer (unlocks full 128-bit PIE burst copy!);
  // fall back cleanly to OPI PSRAM if internal heap is fragmented.
  frame = static_cast<uint16_t *>(heap_caps_aligned_alloc(
      32, aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (!frame) {
    frame = static_cast<uint16_t *>(heap_caps_aligned_alloc(
        32, aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  }
  bgCache = static_cast<uint16_t *>(heap_caps_aligned_alloc(
      32, aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (bgCache) scene.setBackgroundCache(bgCache);
  presentFrame = static_cast<uint16_t *>(heap_caps_aligned_alloc(
      32, aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  frameZeroCopySwap = (frame != nullptr && presentFrame != nullptr && !esp_ptr_internal(frame));
  // v43.5: Legacy 2D fishSpriteBuf removed (all 22 species render native 3D + lazy 55 KiB Guide thumbnails!);
  // cache prop sprites in OPI PSRAM to keep internal SRAM headroom rock-solid for Wi-Fi / WebServer / DMA.
  const size_t propPx = aquarium::Scene::propSpriteCachePixels();
  propSpriteBuf = static_cast<uint32_t *>(heap_caps_malloc(propPx * sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (propSpriteBuf) scene.setPropSpriteCache(propSpriteBuf, propPx);
  allocHotSramCaches();

  // Release CST3530 reset HIGH now so its 500ms boot window overlaps completely with LCD_Init()!
  TOUCH2_ReleaseReset();
  // On pure-battery cold boot, give the 3V3 LDO & ST7789 charge-pump rails an extra 30ms to settle before SPI init.
  if (power.bootedFromBatteryKey()) delay(30);
  LCD_Init();
  const uint32_t lcdDoneMs = millis() - bootT0;
  // v19.0 Silky Crayon Cold-Boot Progress Bar: light gently right after LCD_Init so FFat/Album/Audio mount feels alive!
  const uint8_t bootBl = scene.isNightlightMode()
      ? 14u : std::min<uint8_t>(36u, std::max<uint8_t>(16u, scene.dayBrightnessValue()));
  bool blInitOk = false;
  uint32_t blDoneMs = 0;
  if (frame) {
    aquarium::drawBootProgressScreen(frame, 0.35f, 0, &scene);
    LCD_DrawLandscape(frame);
    LCD_Backlight = bootBl;
    blInitOk = Backlight_Init();
    blDoneMs = millis() - bootT0;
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
    aquarium::drawBootProgressScreen(frame, 0.62f, 1, &scene);
    LCD_DrawLandscape(frame);
  }
  if (ffatOk) {
    // v43.3 Instant cold boot: read only the 104B Polaroid metadata index (~5ms) now;
    // actual 153KB snapshots stream silently on Core 0 idle priority AFTER Frame 1!
    polaroidMutex = xSemaphoreCreateMutex();
    polaroidStore.loadMetaIndex(polaroidMetas, polaroidDiskIdx, polaroidGalleryCount, polaroidGalleryHead, polaroidTotalShots);
    for (int i = 0; i < PolaroidGalleryCap; ++i) polaroidSlotLoaded[i] = false;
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
      // Priority 2 on Core 0: matches audio & stays strictly above idle-priority Wi-Fi sync & lazy album loader!
      if (xTaskCreatePinnedToCore(lcdDisplayTask, "lcd_spi", 4096, nullptr, 2, nullptr, 0) == pdPASS) {
        lcdAsyncReady = true;
      }
    }
  }
  if (frame) {
    aquarium::drawBootProgressScreen(frame, 0.90f, 2, &scene);
    LCD_DrawLandscape(frame);
  }
  Wire.begin(11, 10, 400000); // 400 kHz Fast-Mode I2C for QMI8658C IMU & PCF85063A RTC (cuts per-frame IMU read 4x!)
  Wire.setTimeOut(10);
  imuReady = imu.begin();
  updateDaylight(true); // Sync RTC clock, date, day/night sky & daily greeting BEFORE rendering Frame 1!
  touchReady = TOUCH2_FinishInit();
  if (touchReady) Wire1.setTimeOut(10);
  audioReady = audio.begin();
  audio.setMuted(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
  audio.setRainLevel(scene.rainAudioLevel());
  audio.setSnowLevel(scene.snowAudioLevel());
  audio.setWindLevel(scene.windAudioLevel());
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
  if (ffatOk && polaroidGalleryCount > 0 && polaroidMutex) {
    polaroidBgLoading = true;
    if (xTaskCreatePinnedToCore(polaroidLazyLoadTask, "aq_pload", 4096, nullptr, tskIDLE_PRIORITY, nullptr, 0) != pdPASS) {
      polaroidBgLoading = false;
    }
  }
  Serial.printf("aquarium imu=%s axes=%d,%d audio=%s muted=%d vol=%u ambient=%d fish=%u vbat=%.2fV pct=%d usb=%d key_boot=%d\n",
                imuReady ? "QMI8658C" : "unavailable", screenAxes.right, screenAxes.down,
                audioReady ? "PCM5101" : "unavailable", scene.isMuted(), scene.volume(), scene.isAmbientSound(),
                scene.fishCount(), pwr.voltage, int(pwr.percent), pwr.usbPowered ? 1 : 0, power.bootedFromBatteryKey() ? 1 : 0);
  const esp_partition_t *bootPart = esp_ota_get_running_partition();
  Serial.printf("aquarium boot fw=%s slot=%s setup_ms=%lu reset=%d psram=%u framebuffer=%s fcache=%d pcache=%d ffat=%d album=%u touch=%s rtc_min=%d progress=%s\n",
                aquarium::FirmwareVersion,
                (bootPart && bootPart->label[0]) ? bootPart->label : "app0",
                (unsigned long)(millis() - bootT0), esp_reset_reason(), unsigned(ESP.getPsramSize()),
                frame ? "ok" : "unavailable",
                0, propSpriteBuf != nullptr,
                polaroidStore.isReady() ? 1 : 0, unsigned(polaroidGalleryCount),
                touchReady ? "CST3530" : "unavailable", rtcMinutes,
                restored ? "restored" : progressReady ? "default" : "unavailable");
  // Persistent cold-boot black-box flight recorder: prints previous unplugged battery boot on next USB connect!
  if (progressReady) {
    BootTraceRecord loaded{};
    if (progressStore.getBytesLength("boot_tr") == sizeof(loaded) &&
        progressStore.getBytes("boot_tr", &loaded, sizeof(loaded)) == sizeof(loaded) &&
        loaded.magic == BootTraceMagic) {
      prevBootTrace = loaded;
      hasPrevBootTrace = true;
      printBootTraceLine("prev_boot", prevBootTrace);
    }
    curBootTrace = {};
    curBootTrace.magic = BootTraceMagic;
    curBootTrace.bootSeq = hasPrevBootTrace ? (prevBootTrace.bootSeq + 1u) : 1u;
    curBootTrace.setupMs = millis() - bootT0;
    curBootTrace.lcdDoneMs = lcdDoneMs;
    curBootTrace.blDoneMs = blDoneMs;
    curBootTrace.vbatMv = static_cast<uint16_t>(std::max(0.0f, std::min(65535.0f, pwr.voltage * 1000.0f + 0.5f)));
    curBootTrace.resetReason = static_cast<uint8_t>(esp_reset_reason());
    curBootTrace.flags = uint8_t(
        (power.bootedFromBatteryKey() ? 1u : 0u) |
        (pwr.usbPowered ? 2u : 0u) |
        (blInitOk ? 4u : 0u) |
        (frame ? 8u : 0u) |
        (touchReady ? 16u : 0u) |
        (imuReady ? 32u : 0u));
    curBootTrace.bootBl = bootBl;
    // Persist NVS boot trace ONLY on anomaly (or to clear a previous anomaly) to avoid routine Flash wear!
    const bool curAnomaly = (!blInitOk || !frame || curBootTrace.setupMs > 5000UL || curBootTrace.lcdDoneMs > 2500UL);
    const bool prevAnomaly = hasPrevBootTrace &&
        (((prevBootTrace.flags & 12u) != 12u) || prevBootTrace.setupMs > 5000UL || prevBootTrace.lcdDoneMs > 2500UL);
    if (curAnomaly || prevAnomaly) {
      progressStore.putBytes("boot_tr", &curBootTrace, sizeof(curBootTrace));
    }
  }
  // v21.0 7x24 Hardware Task Watchdog (15s timeout on loopTask -> automatic recovery from any rare bus hang!)
  {
    const esp_task_wdt_config_t wdtCfg = {15000, 0, true};
    esp_err_t we = esp_task_wdt_reconfigure(&wdtCfg);
    if (we == ESP_ERR_INVALID_STATE) we = esp_task_wdt_init(&wdtCfg);
    if (we == ESP_OK && esp_task_wdt_add(nullptr) == ESP_OK) wdtActive = true;
  }
  lastFrameUs = micros();
  bootReadyMs = lastReportMs = lastActivityMs = millis();
}

static void drawDiagnosticsOverlay(uint32_t nowMs, const aquarium::PowerStatus &pwr, bool lowBatEco);
static void drawPolaroidAlbumOverlay();
static inline uint8_t currentUiScreenKey() {
  const uint8_t uiModeCode = guide.diagnosticsOpened() ? 4u
                           : guide.albumSlideshow() ? 5u
                           : guide.albumOpened() ? 3u
                           : guide.guideGridOpened() ? 6u
                           : guide.opened() ? 1u
                           : guide.settingsOpened() ? 2u : 0u;
  return static_cast<uint8_t>(uiModeCode | (static_cast<uint8_t>(scene.theme()) << 3));
}

static void enterScreenOffCleanly(const char *reason, bool byFlip, uint32_t nowMs, uint16_t fadeMs = 280) {
  Serial.printf("aquarium screen OFF (%s)\n", reason);
  flipSlept = byFlip;
  bootFadeActive = false;
  screenOffSinceMs = nowMs;
  lastSleepImuMs = nowMs;
  criticalBatSinceMs = 0;
  touchWake.reset();
  motion.consumeDoubleKnock();
  motion.consumeGentleKnock();
  guide.cancel();
  dragGesture.cancel(scene);
  suppressTouchUntilRelease = false;
  suppressReleaseSamples = 0;
  // Immediately flush any pending NVS progress & settings before sleeping so battery removal never loses changes!
  if (curBootTrace.magic == BootTraceMagic && curBootTrace.offMs == 0u) {
    curBootTrace.offMs = nowMs ? nowMs : 1u;
    curBootTrace.offReasonCode = encodeScreenOffReason(reason);
  }
  flushSettingsNvsIfDue(nowMs, true);
  saveProgressIfDue(nowMs, true);
  power.setMode(aquarium::PowerMode::ScreenOff);
  audio.stop();
  if (smoothBrightness > 0.2f) fadeBacklight(smoothBrightness, 0.0f, fadeMs);
  else Set_Backlight_Fine(0.0f);
  smoothBrightness = 0.0f;
  smoothTiltX = smoothTiltY = 0.0f;
  appliedBrightness = 0;
  appliedDuty10 = 0;
  waitLcdIdle();
  LCD_Sleep(true);
  enterSleepCpuClock();
}

static void wakeScreenCleanly(const char *reason, bool fromUsbStandby, uint32_t nowMs) {
  Serial.printf("aquarium screen ON (%s)\n", reason);
  if (curBootTrace.magic == BootTraceMagic && curBootTrace.wakeMs == 0u) {
    curBootTrace.wakeMs = nowMs ? nowMs : 1u;
    curBootTrace.wakeReasonCode = encodeWakeReason(reason, fromUsbStandby);
  }
  flipSlept = false;
  criticalBatSinceMs = 0;
  touchWake.reset();
  motion.consumeDoubleKnock();
  motion.consumeGentleKnock();
  guide.cancel();
  dragGesture.cancel(scene);
  suppressTouchUntilRelease = false;
  suppressReleaseSamples = 0;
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
  if (awaySec >= 3600.0f && !pwr.ecoMode && (wifiSsid[0] || wifiSsid2[0])) {
    pendingWakeNetSync = true;
  }
  if (frame) {
    if (guide.diagnosticsOpened()) drawDiagnosticsOverlay(nowMs, pwr, pwr.ecoMode);
    else if (guide.albumOpened()) drawPolaroidAlbumOverlay();
    else if (guide.opened()) aquarium::drawFishGuide(frame, guide.page(), scene.time, guide.position(), &scene, guide.previewReaction(), guide.selectedWonderSlot(), polaroidGalleryCount, guide.guideGridOpened(), guide.sceneryTab(), guide.previewYaw(), guide.previewPitch(), guide.previewSpinning());
    else if (guide.settingsOpened()) aquarium::drawSettingsMenu(frame, scene, pwr, guide.settingsTab(), editClockMin, guide.clearCacheStage(), guide.clearCacheTimeFrac(), guide.touchShutdownHold());
    else aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup());
    LCD_DrawLandscape(frame);
  }
  lastUiScreenKey = currentUiScreenKey();
  uiFadeStep = 0;
  uint8_t wakeBright = scene.brightness();
  if (!scene.isNightlightMode() && scene.isAutoDimEnabled() && !scene.isCurtainActive() && rtcMinutes >= 0 &&
      (!hasManualBright || nowMs - lastManualBrightMs >= 1800000UL)) {
    wakeBright = aquarium::autoDimTargetBrightness(rtcMinutes, scene.dayBrightnessValue(), scene.nightBrightnessValue());
  }
  if (pwr.ecoMode && wakeBright > 50) wakeBright = 50;
  smoothTiltX = smoothTiltY = 0.0f;
  fadeBacklight(0.0f, float(wakeBright), 320);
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

__attribute__((noinline))
static void serviceScreenOffMode(uint32_t nowMs) {
  pollBackgroundNetSync();
  if (power.currentMode() == aquarium::PowerMode::ScreenOff) {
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
        smoothBrightness = 0.0f;
        appliedBrightness = 0;
        appliedDuty10 = 0;
        Set_Backlight_Fine(0.0f);
        LCD_Sleep(false);
        if (frame) {
          const auto apwr = power.status();
          scene.setPowerHint(apwr.percent, apwr.usbPowered, apwr.ecoMode);
          aquarium::drawAquarium(frame, scene, &apwr, guide.activePopup());
          LCD_DrawLandscape(frame);
        }
        lastUiScreenKey = currentUiScreenKey();
        uiFadeStep = 0;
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
      const float sleepImuDt = lastSleepImuMs ? std::max(0.01f, std::min(0.25f, float(nowMs - lastSleepImuMs) * 0.001f)) : 0.025f;
      lastSleepImuMs = nowMs;
      motion.update(ax, ay, az, sleepImuDt);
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
      lastSleepImuMs = millis();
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
}

__attribute__((noinline))
static bool serviceActiveImuAndNetwork(uint32_t nowMs, float dt, bool lowBatEco) {
  float gx = 0.0f, gy = 0.0f, gz = 0.0f;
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
    const float imuDt = std::min(dt, 0.06f);
    if (motion.update(ax, ay, az, imuDt)) {
      scene.shake();
      ++shakeEvents;
      lastActivityMs = nowMs;
    }
    motion.updateGyro(gx, gy, gz, imuDt);
    if (motion.faceDownSleeping()) {
      if (scene.isAlarmRinging()) {
        scene.dismissAlarm();
        Serial.println("aquarium sunrise alarm dismissed by flip");
      }
      enterScreenOffCleanly("flip face-down", true, nowMs, 260);
      return true;
    }
    const int8_t wristFlick = motion.consumeWristFlick();
    if (wristFlick != 0) {
      if (guide.opened() && !guide.guideGridOpened() && !guide.previewSpinning()) {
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
    const float rawTx = motion.tiltX();
    const float rawTy = motion.tiltY();
    if (fabsf(rawTx) > 0.16f || fabsf(rawTy) > 0.16f) lastActivityMs = nowMs;
    // Gentle exponential low-pass + zero-snap micro-clamp for silky jitter-free water horizon tilt
    const float tiltAlpha = std::min(1.0f, imuDt * 14.0f);
    smoothTiltX += (rawTx - smoothTiltX) * tiltAlpha;
    smoothTiltY += (rawTy - smoothTiltY) * tiltAlpha;
    if (fabsf(smoothTiltX) < 0.006f && fabsf(rawTx) < 0.006f) smoothTiltX = 0.0f;
    if (fabsf(smoothTiltY) < 0.006f && fabsf(rawTy) < 0.006f) smoothTiltY = 0.0f;
    scene.setTilt(smoothTiltX, smoothTiltY);
    scene.setGyroSlosh(motion.gyroSloshX(), motion.gyroSloshY());
  } else {
    smoothTiltX = smoothTiltY = 0.0f;
    scene.setTilt(0, 0);
    scene.setGyroSlosh(0, 0);
  }
  pollBackgroundNetSync();
  pollImuCalibration();
  // Non-blocking background Wi-Fi auto-sync on Core 0:
  // 1) Always refreshes NTP/HTTP-Date + timezone + weather once on boot (even if stale RTC/temp exists!),
  // 2) Refreshes after waking from >=1h sleep,
  // 3) Retries once at 35s if boot sync did not acquire fresh time,
  // 4) Silent hourly refresh while active & idle.
  const bool hasWifiCreds = (wifiSsid[0] != '\0' || wifiSsid2[0] != '\0');
  const bool syncEligible = !lowBatEco && hasWifiCreds && !bgNetSyncRunning && !pendingNetSync &&
                            !pendingWifiPortal && !pendingPhoneStudio;
  if (!bootAutoSyncDone && !bootFadeActive && totalFrames >= 12) {
    bootAutoSyncDone = true;
    if (syncEligible) {
      startBackgroundNetSync(9500);
    }
  } else if (pendingWakeNetSync && syncEligible && !guide.overlayOpen() && !dragGesture.captured()) {
    pendingWakeNetSync = false;
    startBackgroundNetSync(9500);
  } else if (!bootRetrySyncDone && bootAutoSyncDone && !bootSyncSucceededTime && nowMs >= 35000UL &&
             syncEligible && !guide.overlayOpen() && !dragGesture.captured()) {
    bootRetrySyncDone = true;
    startBackgroundNetSync(10500);
  } else if (syncEligible && !guide.overlayOpen() && !dragGesture.captured() &&
             (!scene.pomodoroActive() || scene.pomodoroRemainingSec() > 90) &&
             (nowMs - lastNetSyncMs >= 3600000UL)) {
    startBackgroundNetSync(9500);
  }
  return false;
}

__attribute__((noinline))
static void serviceActiveAudioAndBacklight(uint32_t nowMs, float dt, uint32_t autoSleepMs,
                                           const aquarium::PowerStatus &pwr, bool lowBatEco) {
  const float bedtimeFade = scene.sunriseWakeNeeded() ? 1.0f : aquarium::bedtimeFadeFactor(nowMs - lastActivityMs, autoSleepMs);
  if (scene.isAlarmRinging()) {
    // Scheduled Sunrise Wake-Up Alarm overrides manual mute so bedtime muting never silently misses wake-up!
    const uint8_t alarmVol = std::max<uint8_t>(scene.storedVolume(), 48);
    audio.setMuted(false);
    audio.setVolume(alarmVol);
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
  audio.setSnowLevel(scene.snowAudioLevel());
  audio.setWindLevel(scene.windAudioLevel());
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
  // Silky 4-frame (~0.13s) 2-px SWAR cross-fade transition whenever opening/closing Album/Guide/Grid/Settings/Diagnostics or switching Theme!
  const uint8_t curScreenKey = currentUiScreenKey();
  if (totalFrames > 2 && curScreenKey != lastUiScreenKey && fadeFrame) {
    // If transitioning Card -> Grid mid-hold on the Guide Book button while already fading from Tank,
    // keep the original Tank fadeFrame snapshot to deliver ONE seamless fade instead of flashing twice!
    if (!(uiFadeStep > 0 && guide.guideGridOpened() && (lastUiScreenKey & 7u) == 1u)) {
      const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
      memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
    }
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
}

__attribute__((noinline))
static void drawDiagnosticsOverlay(uint32_t nowMs, const aquarium::PowerStatus &pwr, bool lowBatEco) {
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
  dv.cpuMhz = static_cast<uint16_t>(currentCpuMhz ? currentCpuMhz : 240u);
  dv.stepTenthsMs = diagStepTenths;
  dv.seabedTenthsMs = diagSeabedTenths;
  dv.fishTenthsMs = diagFishTenths;
  const char *activeSsid = scene.networkSsid();
  if (!activeSsid || !activeSsid[0]) activeSsid = wifiSsid[0] ? wifiSsid : wifiSsid2;
  strncpy(dv.wifiSsid, activeSsid ? activeSsid : "", sizeof(dv.wifiSsid) - 1);
  dv.wifiSsid[sizeof(dv.wifiSsid) - 1] = '\0';
  memcpy(dv.fpsHist, fpsHistBuf, sizeof(dv.fpsHist));
  dv.fpsHistCount = fpsHistCount;
  dv.fpsHistHead = fpsHistHead;
  aquarium::drawDiagnosticsCard(frame, dv, scene.time);
}

__attribute__((noinline))
static void drawPolaroidAlbumOverlay() {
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
}

__attribute__((noinline))
static void applyUiCrossFade() {
  constexpr uint8_t FadeFrames = 4;
  const unsigned a = (unsigned(uiFadeStep) * 16u) / (FadeFrames + 1u);
  const unsigned inv = 16u - a;
  uint32_t *dst32 = reinterpret_cast<uint32_t *>(frame);
  const uint32_t *src32 = reinterpret_cast<const uint32_t *>(fadeFrame);
  constexpr int Pairs = (aquarium::W * aquarium::H) / 2;
  for (int i = 0; i < Pairs; ++i) {
    const uint32_t fPair = dst32[i];
    const uint32_t dPair = src32[i];
    const uint32_t f0 = fPair & 0xFFFFu;
    const uint32_t d0 = dPair & 0xFFFFu;
    const uint32_t s0 = (f0 | (f0 << 16)) & 0x07E0F81Fu;
    const uint32_t b0 = (d0 | (d0 << 16)) & 0x07E0F81Fu;
    const uint32_t r0 = ((s0 * a + b0 * inv + 0x01004008u) >> 4) & 0x07E0F81Fu;
    const uint32_t o0 = (r0 | (r0 >> 16)) & 0xFFFFu;

    const uint32_t f1 = fPair >> 16;
    const uint32_t d1 = dPair >> 16;
    const uint32_t s1 = (f1 | (f1 << 16)) & 0x07E0F81Fu;
    const uint32_t b1 = (d1 | (d1 << 16)) & 0x07E0F81Fu;
    const uint32_t r1 = ((s1 * a + b1 * inv + 0x01004008u) >> 4) & 0x07E0F81Fu;
    const uint32_t o1 = (r1 | (r1 >> 16)) & 0xFFFFu;

    dst32[i] = o0 | (o1 << 16);
  }
  if (++uiFadeStep > FadeFrames) uiFadeStep = 0;
}

void loop() {
  feedWdt();
  const uint32_t nowMs = millis();
  if (bgNetSyncRunning) power.noteLoadBurst(nowMs, 4500UL);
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
      // Ignore accidental boot-tail release bounces within 700ms of cold startup completing.
      if (nowMs - bootReadyMs >= 700UL) {
        enterScreenOffCleanly("short press", false, nowMs, 300);
      }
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
    serviceScreenOffMode(nowMs);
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
  const bool recentActPre = (nowMs - lastActivityMs < 4500UL) || dragGesture.captured() || guide.previewSpinning() || uiFadeStep > 0;
  const uint16_t pacePreMs = aquarium::adaptiveFrameIntervalMs(pwr.usbPowered, lowBatEco, recentActPre, scene.isNightlightMode());
  const uint32_t targetInterval = std::max<uint32_t>(
      batteryEcoIdle ? EcoFrameIntervalUs : FrameIntervalUs,
      uint32_t(pacePreMs) * 1000u);
  // Keep 5ms fast touch polling active both when CST3530 INT is LOW AND while finishing release debounce!
  const bool touchFastPoll = guide.isHeld() || dragGesture.captured() ||
                             (touchReady && digitalRead(CST3530_INT_PIN) == LOW);
  const uint32_t touchPeriodUs = touchFastPoll ? 5000u
                               : guide.previewSpinning() ? 8000u
                               : guide.overlayOpen() ? 12000u : 22000u;
  if (now - lastTouch >= touchPeriodUs) {
    lastTouch = now;
    pollTouch();
  }
  const uint32_t elapsed = now - lastFrameUs;
  if (elapsed < targetInterval) {
    // Interrupt-aware short sleep (<=4ms): stays responsive to touch INT & Key_BAT while saving full battery idle power!
    const uint32_t remMs = (targetInterval - elapsed) / 1000u;
    const bool pinActive = (touchReady && digitalRead(CST3530_INT_PIN) == LOW) ||
                           (digitalRead(aquarium::power_hw::PinKeyBat) == LOW) ||
                           guide.isHeld() || dragGesture.captured();
    if (!pinActive && remMs >= 4u) vTaskDelay(pdMS_TO_TICKS(4));
    else delay(1);
    return;
  }
  lastFrameUs = now;
  if (nowMs - lastClockMs >= 15000) updateDaylight(false);
  flushSettingsNvsIfDue(nowMs);
  saveProgressIfDue(nowMs);
  const uint32_t renderStart = micros();
  const bool printProf = profNextFrame;
  const bool doProf = printProf || silentDiagProf;
  const float dt = std::min(0.10f, elapsed / 1000000.0f);
  if (serviceActiveImuAndNetwork(nowMs, dt, lowBatEco)) return;
  const uint32_t tAfterImu = doProf ? micros() : 0u;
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
  if (guide.consumeTurntableTick() && !scene.isMuted() && scene.volume() > 0) {
    audio.play(aquarium::SoundEvent::TurntableTick, 0.0f);
  }
  if (!guide.overlayOpen() && (guide.pinchChargeProgress() > 0.08f || guide.pinchSprinkling())) {
    const auto tp = guide.touchPosition();
    scene.anticipateFeed(tp.x, tp.y);
  }
  scene.step(dt);
  const uint32_t tAfterStep = doProf ? micros() : 0u;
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
  serviceActiveAudioAndBacklight(nowMs, dt, autoSleepMs, pwr, lowBatEco);
  const uint32_t tAfterAudio = doProf ? micros() : 0u;
  aquarium::Scene::DrawProfile dp{};
  if (doProf) {
    dp.nowUs = []() -> uint32_t { return micros(); };
    aquarium::Scene::setDrawProfile(&dp);
  }
  if (guide.diagnosticsOpened()) {
    drawDiagnosticsOverlay(nowMs, pwr, lowBatEco);
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else if (guide.albumOpened()) {
    drawPolaroidAlbumOverlay();
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else if (guide.opened()) {
    aquarium::drawFishGuide(frame, guide.page(), scene.time, guide.position(), &scene, guide.previewReaction(), guide.selectedWonderSlot(), polaroidGalleryCount, guide.guideGridOpened(), guide.sceneryTab(), guide.previewYaw(), guide.previewPitch(), guide.previewSpinning());
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else if (guide.settingsOpened()) {
    aquarium::drawSettingsMenu(frame, scene, pwr, guide.settingsTab(), editClockMin, guide.clearCacheStage(), guide.clearCacheTimeFrac(), guide.touchShutdownHold());
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else {
    const auto tp = guide.touchPosition();
    // Auto-save crisp HUD-free, border-free storybook postcard Polaroid right after shutter flash settles!
    const bool captureCleanNow = polaroidGallery[0] && scene.polaroidSnapReady() && !polaroidSnapCapturedThisShot;
    if (captureCleanNow) {
      scene.draw(frame, false, true);
      savePolaroidSnapshot(frame, true);
      polaroidSnapCapturedThisShot = true;
      scene.drawPolaroidBorderOverlay(frame);
      aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup(), guide.pressedButton(),
                             guide.pinchChargeProgress(), tp.x, tp.y, guide.pinchSprinkling(), guide.popupEase(), true);
    } else {
      aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup(), guide.pressedButton(),
                             guide.pinchChargeProgress(), tp.x, tp.y, guide.pinchSprinkling(), guide.popupEase());
      if (polaroidGallery[0] && !scene.polaroidFrameActive()) {
        polaroidSnapCapturedThisShot = false;
      }
    }
  }
  if (doProf) aquarium::Scene::setDrawProfile(nullptr);
  if (uiFadeStep > 0 && fadeFrame) {
    applyUiCrossFade();
  }
  const uint32_t renderEnd = micros();
  const uint32_t syncUs = submitFrameAsync();
  const uint32_t end = micros();
  if (doProf) {
    if (printProf) profNextFrame = false;
    silentDiagProf = false;
    profImuUs = tAfterImu - renderStart;
    profStepUs = tAfterStep - tAfterImu;
    profAudioUs = tAfterAudio - tAfterStep;
    profDrawUs = renderEnd - tAfterAudio;
    profSyncUs = syncUs;
    if (dp.fishUs > 0u) {
      diagStepTenths = static_cast<uint16_t>(std::min<uint32_t>(999u, (profStepUs + 50u) / 100u));
      diagSeabedTenths = static_cast<uint16_t>(std::min<uint32_t>(999u, (dp.seabedPropsUs + 50u) / 100u));
      diagFishTenths = static_cast<uint16_t>(std::min<uint32_t>(999u, (dp.fishUs + 50u) / 100u));
    }
    if (printProf) {
      const uint32_t sumStages = dp.bgCopyUs + dp.atmoUs + dp.causticMoonUs + dp.midPropsUs + dp.seabedPropsUs + dp.fishUs + dp.babyUs + dp.fgWorldUs;
      const uint32_t hudUs = profDrawUs > sumStages ? (profDrawUs - sumStages) : 0u;
      Serial.printf("aquarium prof imu=%lu step=%lu audio=%lu draw=%lu sync=%lu total=%lu zbuf_int=%d frame_int=%d hot_int=%d cpu=%u heap=%u\n",
                    (unsigned long)profImuUs, (unsigned long)profStepUs, (unsigned long)profAudioUs,
                    (unsigned long)profDrawUs, (unsigned long)profSyncUs, (unsigned long)(end - renderStart),
                    fish3dZBufSram && esp_ptr_internal(fish3dZBufSram) ? 1 : 0,
                    frame && esp_ptr_internal(frame) ? 1 : 0,
                    hotPropSramBuf && esp_ptr_internal(hotPropSramBuf) ? 1 : 0,
                    unsigned(getCpuFrequencyMhz()), unsigned(ESP.getFreeHeap()));
      Serial.printf("aquarium stages bg=%lu(rebake=%u) atmo=%lu caust=%lu mid=%lu(v=%lu,k=%lu,l=%lu,c=%lu) seabed=%lu fish=%lu baby=%lu fg=%lu hud=%lu\n",
                    (unsigned long)dp.bgCopyUs, unsigned(dp.bgRebaked), (unsigned long)dp.atmoUs,
                    (unsigned long)dp.causticMoonUs, (unsigned long)dp.midPropsUs,
                    (unsigned long)dp.subMidVeilUs, (unsigned long)dp.subMidKelpUs,
                    (unsigned long)dp.subMidLmUs, (unsigned long)dp.subMidCaveUs,
                    (unsigned long)dp.seabedPropsUs, (unsigned long)dp.fishUs, (unsigned long)dp.babyUs,
                    (unsigned long)dp.fgWorldUs, (unsigned long)hudUs);
      Serial.printf("aquarium subfish #%u zinit=%lu body=%lu face=%lu tail=%lu dfin=%lu pec=%lu\n",
                    unsigned(dp.subFishSp), (unsigned long)dp.subZInitUs, (unsigned long)dp.subBodyUs,
                    (unsigned long)dp.subFaceUs, (unsigned long)dp.subTailUs,
                    (unsigned long)dp.subDfinUs, (unsigned long)dp.subPecUs);
      Serial.print("aquarium fish_us");
      for (uint8_t fi = 0; fi < dp.fishLogged; ++fi) {
        Serial.printf(" #%u=%lu", unsigned(dp.fishSp[fi]), (unsigned long)dp.fishEachUs[fi]);
      }
      Serial.println();
    }
  }
  // Catch mid-frame taps immediately right after pushing frame to LCD DMA!
  if (touchReady && (digitalRead(CST3530_INT_PIN) == LOW || guide.isHeld() || dragGesture.captured())) {
    lastTouch = end;
    pollTouch();
  }
  renderTotalUs += renderEnd - renderStart;
  transferTotalUs += syncUs;
  const uint32_t workMs = (end - now) / 1000;
  ++workHistogram[workMs < 100 ? workMs : 100];
  ++totalFrames;
  ++sampleFrames;
  if (otaConfirmPending && totalFrames >= 15u && (nowMs - bootReadyMs >= 5000UL)) {
    if (progressReady) {
      progressStore.putUChar("ota_pend", 0u);
      progressStore.putUChar("ota_tries", 0u);
    }
    otaConfirmPending = false;
    Serial.println("aquarium OTA confirmed healthy!");
  }
  // Adaptive Eco-FPS pacing + v22.0 Pure-Battery Smart CPU Scaling (80 / 160 / 240 MHz)!
  const bool recentAct = (nowMs - lastActivityMs < 4500UL) || dragGesture.captured() || guide.previewSpinning() || uiFadeStep > 0;
  const bool netBusy = bgNetSyncRunning || pendingNetSync || pendingWifiPortal || pendingPhoneStudio;
  const uint32_t wantCpuMhz = aquarium::recommendedActiveCpuMhz(
      pwr.usbPowered, scene.isNightlightMode(), scene.pureView() == aquarium::PureViewMode::BigClock,
      lowBatEco, recentAct, guide.overlayOpen(), netBusy);
  setActiveCpuClockMhz(wantCpuMhz);
}
