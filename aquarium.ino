#include <Arduino.h>
#include <atomic>
#include <new>
#include <Preferences.h>
#include <nvs.h>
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
#include "src/park.h"
#include "src/daylight.h"
#include "src/fish_guide.h"
#include "src/grass_drag.h"
#include "src/progress_state.h"
#include "src/motion.h"
#include "src/qmi_motion.h"
#include "src/imu_recovery.h"
#include "src/audio_pcm5101.h"
#include "src/power_manager.h"
#include "src/wifi_weather.h"
#include "src/phone_studio.h"
#include "src/polaroid_store.h"
#include "src/time_utils.h"
#include "src/storage_manager.h"
#include "src/audio_upload_session.h"
#include "src/audio_diagnostics.h"
#include "src/gallery_index.h"
#include "src/gallery_recovery.h"
#include "src/sleep_policy.h"
#include "src/concurrency_guard.h"
#include "src/persistence_guard.h"
#include "src/diagnostics.h"
#include "src/rtc_clock_sync.h"

static aquarium::Scene scene;
static aquarium::FishGuide guide;
static aquarium::AquariumDragGesture dragGesture;
static aquarium::Pcm5101Audio audio;
static aquarium::PowerManager power;
static aquarium::TouchDoubleTapWake touchWake;
static aquarium::SleepWakeController sleepCtrl;
static aquarium::NvsPersistenceTracker nvsTracker;
static aquarium::MonotonicClock64 monoClock;
static aquarium::ClockSyncController clockSync;
static aquarium::PerfStatsTracker perfStats;
static bool audioReady;
static aquarium::ArmedTimestampMs criticalBatSince{};
static Preferences progressStore;
static bool progressReady;
static aquarium::park::Park park;
static uint32_t parkRetryMs;
static uint32_t parkLastWriteMs;
static uint32_t parkLoadRetryMs;
static uint8_t parkConsecFails;
static uint8_t parkLoadRetryFails;
static bool parkObscuredByAlarm = false;
static aquarium::park::RtcTimeSourceTracker &rtcTimeTracker = clockSync.tracker;
static uint8_t parkIoBufA[aquarium::park::ParkSlotBufBytes];
static uint8_t parkIoBufB[aquarium::park::ParkSlotBufBytes];
static bool resetRawTouchEdge = false;
struct BootTraceRecord;

static aquarium::park::SlotReadStatus readParkNvsSlot(int slot, uint8_t *buf, size_t cap, size_t &outLen) {
  using RS = aquarium::park::SlotReadStatus;
  outLen = 0u;
  if (!progressReady || !buf || cap == 0u) return RS::ReadError;
  nvs_handle_t h = 0;
  esp_err_t err = nvs_open("aquarium", NVS_READONLY, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND) return RS::NotFound;
  if (err != ESP_OK) return RS::ReadError;
  const char *key = slot ? "park_b" : "park_a";
  size_t len = 0u;
  err = nvs_get_blob(h, key, nullptr, &len);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    nvs_close(h);
    return RS::NotFound;
  }
  if (err == ESP_ERR_NVS_TYPE_MISMATCH) {
    nvs_close(h);
    return RS::Corrupted;
  }
  if (err != ESP_OK) {
    nvs_close(h);
    return RS::ReadError;
  }
  if (len == 0u) {
    nvs_close(h);
    return RS::Corrupted;
  }
  if (len > cap) {
    outLen = len;
    nvs_close(h);
    return RS::Oversized;
  }
  err = nvs_get_blob(h, key, buf, &len);
  nvs_close(h);
  if (err != ESP_OK || len == 0u || len > cap) return RS::ReadError;
  outLen = len;
  return RS::Ok;
}

static bool flushPark(bool force = false, uint32_t budgetStartMs = 0u, bool criticalBattery = false) {
  if (park.purpleThemeDirty && !park.isReadOnly() && progressReady) {
    if (progressStore.putBool("park_blue", park.purpleThemeOff)) park.purpleThemeDirty = false;
  }
  if (park.universalFoodDirty && !park.isReadOnly() && progressReady) {
    if (progressStore.putBool("park_unioff", park.universalFoodOff)) park.universalFoodDirty = false;
  }
  if (!park.dirty || park.isReadOnly()) return true;
  const uint32_t nowMs = millis();
  if (!force) {
    if (park.hasPermanentSaveError()) return false;
    if (!park.active() && parkConsecFails >= 5u) return false;
    if (park.settingOnlyDirty && park.page == aquarium::park::Controls &&
        !aquarium::elapsedMs(nowMs, parkLastWriteMs, 1500u)) {
      return true;
    }
    // Avoid synchronous Flash-write micro-stutters mid-motion-game (pause/exit/result/shutdown still flush immediately!)
    if (park.playing() && park.motionGame() && !park.saveError &&
        !aquarium::elapsedMs(nowMs, parkLastWriteMs, 30000u)) {
      return true;
    }
    const uint8_t shift = parkConsecFails > 0u ? uint8_t(std::min<uint8_t>(parkConsecFails - 1u, 4u)) : 0u;
    const uint32_t backoffMs = std::min<uint32_t>(60000u, 4000u << shift);
    if (park.saveError && !aquarium::elapsedMs(nowMs, parkRetryMs, backoffMs)) return false;
  } else if (budgetStartMs != 0u &&
             !aquarium::NvsPersistenceTracker::withinShutdownBudget(budgetStartMs, nowMs, criticalBattery)) {
    return false;
  }
  parkRetryMs = nowMs;
  const int targetSlot = (park.lastValidSlot >= 0) ? (1 - int(park.lastValidSlot)) : int((park.data.seq + 1u) & 1u);
  const char *attemptedKey = targetSlot ? "park_b" : "park_a";
  const bool saved = park.saveEncoded([](int slot, const uint8_t *buf, size_t len) {
    if (!progressReady || !buf || len == 0u || len > sizeof(parkIoBufB)) return false;
    const char *key = slot ? "park_b" : "park_a";
    return progressStore.putBytes(key, buf, len) == len &&
           progressStore.getBytesLength(key) == len &&
           progressStore.getBytes(key, parkIoBufB, len) == len &&
           memcmp(buf, parkIoBufB, len) == 0;
  }, parkIoBufA, sizeof(parkIoBufA));
  if (saved) {
    parkConsecFails = 0u;
    parkLastWriteMs = nowMs;
    nvsTracker.noteFlushOutcome(true, nowMs, monoClock.uptimeSec(nowMs));
    park.sync(scene);
    return true;
  }
  const auto err = park.lastSaveError;
  if (park.hasPermanentSaveError()) {
    // Non-transient encode/state validation failure: keep previous NVS slot intact and stop retry storm.
    Serial.printf("aquarium park save rejected err=%s key=%s has_round=%u game=%u lvl=%d\n",
                  aquarium::park::parkSaveErrorAscii(err), attemptedKey,
                  unsigned(park.data.hasRound), unsigned(park.data.r.game), park.data.r.level);
    if (park.playing()) park.pause();
    return false;
  }
  if (parkConsecFails < 255u) ++parkConsecFails;
  nvsTracker.noteFlushOutcome(false, nowMs, monoClock.uptimeSec(nowMs), attemptedKey);
  Serial.printf("aquarium park save failed err=%s key=%s fails=%u\n",
                aquarium::park::parkSaveErrorAscii(err), attemptedKey, unsigned(parkConsecFails));
  if (park.playing()) park.pause();
  return false;
}

static aquarium::park::ParkLoadStatus loadParkFromNvs(bool seedIfEmpty = true) {
  const auto st = park.loadSlots(readParkNvsSlot, parkIoBufA, parkIoBufB, sizeof(parkIoBufA));
  Serial.printf("aquarium park load status=%s ro=%d retry=%d seq=%lu fut_ver=%u over_len=%u\n",
                aquarium::park::parkLoadStatusAscii(st), park.isReadOnly() ? 1 : 0,
                park.loadRetryNeeded ? 1 : 0, (unsigned long)park.data.seq,
                unsigned(park.detectedFutureVersion), unsigned(park.detectedOversizedBytes));
  if (st == aquarium::park::ParkLoadStatus::Empty && seedIfEmpty) {
    park.data.seed = esp_random() | 1u;
  }
  if (!park.isReadOnly()) {
    parkLoadRetryFails = 0u;
    park.setDate(clockSync.date.code(), clockSync.effectiveTimeSource());
    if (park.migrationPending) flushPark(false);
    park.sync(scene);
  }
  return st;
}

static bool retryParkLoadIfNeeded(uint32_t nowMs) {
  if (!park.loadRetryNeeded || park.dirty) return false;
  const uint8_t shift = parkLoadRetryFails > 0u ? uint8_t(std::min<uint8_t>(parkLoadRetryFails - 1u, 4u)) : 0u;
  const uint32_t backoffMs = std::min<uint32_t>(60000u, 4000u << shift);
  if (parkLoadRetryFails > 0u && !aquarium::elapsedMs(nowMs, parkLoadRetryMs, backoffMs)) return false;
  parkLoadRetryMs = nowMs;
  if (!progressReady) progressReady = progressStore.begin("aquarium", false);
  const auto st = loadParkFromNvs(true);
  if (st == aquarium::park::ParkLoadStatus::ReadError) {
    if (parkLoadRetryFails < 255u) ++parkLoadRetryFails;
    return false;
  }
  parkLoadRetryFails = 0u;
  return true;
}
static uint8_t appliedBrightness;
static float smoothBrightness = 0.0f;
static uint16_t appliedDuty10 = 0xFFFFu;
static bool brightnessSlidingNow = false;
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
static aquarium::ArmedTimestampMs lastVolCueAt{};
static bool progressDirty;
static uint32_t recordedMeals;
static uint32_t lastSaveMs;
static uint16_t *frame;
static uint16_t *presentFrame;
static uint16_t *fadeFrame;
static uint8_t uiFadeStep = 0; // 0=idle, 1..4 = silky 0.13s cross-fade between Guide/Settings/Themes!
static uint8_t lastUiScreenKey = 0;
static constexpr int PolaroidGalleryCap = aquarium::PolaroidGalleryCap;
static aquarium::StorageManager storageMgr;
static aquarium::FfatStorageBackend ffatBackend;
static aquarium::StorageMaintenanceCoordinator storageCoord;
static aquarium::GalleryIndexManager galleryIndex;
static aquarium::FfatGalleryFS galleryFs;
static aquarium::FfatAudioFS audioFs;
static aquarium::AudioFlashStore audioStore;
static aquarium::AudioRecoveryReport lastAudioRecovery{};
static aquarium::AudioDiagnosticsTracker audioDiag;
static uint8_t *jukePsramBuf = nullptr;
static uint8_t *sfxPsramBuf = nullptr;
static uint8_t jukeTrackIdx = 0;
static uint8_t savedJukeTrackIdx = 255;
static bool jukeLoaded = false;
static bool jukeIsCustom = false;
static bool jukeAlarmLoaded = false;
static std::atomic<bool> audioBakerRunning{false};
static std::atomic<bool> audioBakerStopReq{false};
static std::atomic<bool> audioUploadActive{false};
static std::atomic<bool> audioPackReadyFlag{false};

static void loadJukeboxTrackNow(uint8_t idx, bool showBanner = false) {
  if (!jukePsramBuf || !audioStore.isReady() || audioBakerRunning.load(std::memory_order_acquire)) return;
  aquarium::StorageAccessLease lease(&storageCoord);
  if (!lease) return;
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
      if (progressStore.putUChar("juke_tr", sel) == 1u) {
        savedJukeTrackIdx = sel;
      } else {
        nvsTracker.noteFlushOutcome(false, millis(), monoClock.uptimeSec(millis()), "juke_tr");
      }
    }
    Serial.printf("aquarium jukebox loaded track=%u custom=%d bytes=%u\n", unsigned(sel), isCust ? 1 : 0, unsigned(n));
  }
}

static void loadAlarmTrackNow() {
  if (!jukePsramBuf || !audioStore.isReady() || audioBakerRunning.load(std::memory_order_acquire)) return;
  aquarium::StorageAccessLease lease(&storageCoord);
  if (!lease) return;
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
  if (!sfxPsramBuf || !audioStore.isReady() || audioBakerRunning.load(std::memory_order_acquire)) return;
  if (sfxIdx == 3u && !audioStore.hasCustomGreet()) return; // Silent unless user uploaded custom voice greeting!
  aquarium::StorageAccessLease lease(&storageCoord);
  if (!lease) return;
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
  {
    aquarium::StorageAccessLease lease(&storageCoord);
    if (lease && !audioBakerStopReq.load(std::memory_order_acquire)) {
      uint8_t *scratch = static_cast<uint8_t *>(heap_caps_malloc(240000u, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (scratch) {
        const uint32_t t0 = millis();
        const bool ok = audioStore.ensureBuiltinPack(scratch, 240000u, &audioBakerYield, &audioBakerStopReq);
        heap_caps_free(scratch);
        audioPackReadyFlag.store(ok, std::memory_order_release);
        if (ok) storageMgr.noteWriteSuccess(ffatBackend);
        else storageMgr.refreshSpace(ffatBackend);
        Serial.printf("aquarium FFat Hi-Fi audio pack baked ok=%d stopped=%d ms=%lu used=%uKB/%uKB\n",
                      ok ? 1 : 0, audioBakerStopReq.load(std::memory_order_acquire) ? 1 : 0,
                      (unsigned long)aquarium::diffMs(millis(), t0),
                      unsigned(audioStore.usedKb()), unsigned(audioStore.totalKb()));
      } else {
        Serial.println("aquarium FFat Hi-Fi audio pack: PSRAM scratch alloc failed");
      }
    }
  }
  audioBakerRunning.store(false, std::memory_order_release);
  vTaskDelete(nullptr);
}
struct PolaroidCacheTag {
  uint8_t phys = aquarium::GallerySlotNone;
  uint32_t shotNum = 0u;
  uint32_t pixelCrc = 0u;
};
static uint16_t *polaroidGallery[PolaroidGalleryCap]{};
static PolaroidCacheTag polaroidCacheTag[PolaroidGalleryCap]{};
static aquarium::FreeRtosMutex polaroidMutex;
static std::atomic<bool> polaroidBgLoading{false};
static std::atomic<bool> polaroidBgStopReq{false};
static std::atomic<uint8_t> polaroidGalleryCount{0};
static uint8_t albumIdx = 0;
static aquarium::ArmedTimestampMs lastManualBrightAt{};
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
static std::atomic<uint32_t> lastLcdPushUs{0};
static uint32_t lastActivityMs;
static int editClockMin = -1;
static bool touchReady;
static QmiMotion imu;
static aquarium::ImuRecoveryController imuRecovery;
static aquarium::ImuState lastLoggedImuState = aquarium::ImuState::Initializing;
static aquarium::MotionInput motion;
static aquarium::ScreenAxes screenAxes;
static int8_t pendingRight;
static uint32_t touchEvents;
static uint32_t imuSamples;
static uint32_t shakeEvents;
static float ax, ay, az;
static uint32_t lastFrameUs;
static uint32_t lastClockMs;
static int &rtcMinutes = clockSync.minutes;
static int savedLastClockMin = -1;
static aquarium::CalendarDate &rtcDate = clockSync.date;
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
static bool bootFadeActive = false;
static uint32_t bootFadeStartMs = 0;
static uint8_t bootFadeStartBrightness = 0;
static std::atomic<bool> bgNetSyncRunning{false};
static std::atomic<bool> bgNetSyncDone{false};
static std::atomic<bool> bgNetSyncCancel{false};
static bool bgNetUsedBackup = false;
static aquarium::NetSyncResult bgNetSyncResult{};
static char bgNetSsid[40]{};
static char bgNetPass[68]{};
static char bgNetSsid2[40]{};
static char bgNetPass2[68]{};
static uint32_t bgNetTimeoutMs = 9500;
static std::atomic<UBaseType_t> bgNetMinStack{0};
static bool writeRtcDateTime(uint16_t year, uint8_t month, uint8_t day,
                             uint8_t hour, uint8_t minute, uint8_t second = 0);
static bool wdtActive = false;
static bool guidePageDirty = false;
static uint8_t savedGuidePage = 0;
static uint8_t prevUnlockedHidden = 0;
static int8_t pendingDiscoverySpecies = -1;
static aquarium::ArmedTimestampMs lastSleepImuAt{};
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
static constexpr uint32_t SetBitWakePol   = 1u << 17;
static constexpr uint32_t SetBitAllMask   = (1u << 18) - 1u;
static inline void markSettingsNvsDirty(uint32_t bits, uint32_t nowMs) {
  nvsTracker.markSettingDirty(bits, nowMs);
}
static inline void feedWdt() {
  if (wdtActive) esp_task_wdt_reset();
}
static bool flushSettingsNvsIfDue(uint32_t nowMs, bool force = false);
static bool saveHatsNow();
static bool saveBottleNotesNow();
static bool saveFishNicknamesNow();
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
static aquarium::ArmedTimestampMs lastFpsHistAt{};
static uint16_t fpsHistFrames = 0;
static aquarium::ArmedTimestampMs lastCritBatCueAt{};
static int8_t lastUsbPowerState = -1;
static uint32_t albumSlideLastMs = 0;
static bool bootGreeted = false;
static constexpr uint32_t FrameIntervalUs = 20000;    // Up to 50 FPS via 80MHz SPI GDMA ping-pong pipeline!
static constexpr uint32_t EcoFrameIntervalUs = 66667; // ~15 FPS eco mode after 2 min idle on pure battery
static uint16_t workHistogram[101];

static bool cpuSleepClocked = false;
static void waitLcdIdle();

// v43.9 (B03+B07): Fixed-physical-slot PSRAM cache + per-generation negative read-fail cache (MUST hold polaroidMutex!).
static uint32_t polaroidFailedMask = 0u;
static uint32_t polaroidFailedGen = 0u;

static void resetPolaroidCacheLocked() {
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    polaroidCacheTag[i] = PolaroidCacheTag{};
  }
  polaroidFailedMask = 0u;
  polaroidFailedGen = 0u;
}

static bool isCacheTagValidForIndexLocked(int cacheIdx) {
  if (cacheIdx < 0 || cacheIdx >= PolaroidGalleryCap) return false;
  const PolaroidCacheTag &tag = polaroidCacheTag[cacheIdx];
  if (tag.phys >= aquarium::GalleryPhysicalSlots) return false;
  const uint8_t cnt = galleryIndex.count();
  for (uint8_t i = 0; i < cnt; ++i) {
    if (galleryIndex.physicalSlotAt(i) == tag.phys) {
      return galleryIndex.slotShotNum(tag.phys) == tag.shotNum &&
             galleryIndex.slotPixelCrc(tag.phys) == tag.pixelCrc;
    }
  }
  return false;
}

static int findCacheIdxForPhysLocked(uint8_t physSlot) {
  if (physSlot >= aquarium::GalleryPhysicalSlots) return -1;
  const uint32_t expectShot = galleryIndex.slotShotNum(physSlot);
  const uint32_t expectCrc  = galleryIndex.slotPixelCrc(physSlot);
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (polaroidGallery[i] && polaroidCacheTag[i].phys == physSlot &&
        polaroidCacheTag[i].shotNum == expectShot &&
        polaroidCacheTag[i].pixelCrc == expectCrc) {
      return i;
    }
  }
  return -1;
}

static int allocCacheIdxForPhysLocked(uint8_t physSlot) {
  const int existing = findCacheIdxForPhysLocked(physSlot);
  if (existing >= 0) return existing;
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (polaroidGallery[i] && polaroidCacheTag[i].phys == aquarium::GallerySlotNone) return i;
  }
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (polaroidGallery[i] && !isCacheTagValidForIndexLocked(i)) return i;
  }
  const uint8_t cnt = galleryIndex.count();
  if (cnt > 0u) {
    const int oldestBuf = findCacheIdxForPhysLocked(galleryIndex.physicalSlotAt(uint8_t(cnt - 1u)));
    if (oldestBuf >= 0) return oldestBuf;
  }
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (polaroidGallery[i]) return i;
  }
  return -1;
}

static const uint16_t *getPolaroidSlot(int newestSlot) {
  if (newestSlot < 0 || newestSlot >= PolaroidGalleryCap) return nullptr;
  aquarium::StorageAccessLease lease(&storageCoord);
  if (!lease) return nullptr;
  aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1500u);
  if (!lk) return nullptr;
  if (!galleryIndex.canBrowse()) return nullptr;
  const uint8_t cnt = galleryIndex.count();
  if (newestSlot >= int(cnt)) return nullptr;
  const uint8_t phys = galleryIndex.physicalSlotAt(uint8_t(newestSlot));
  if (phys >= aquarium::GalleryPhysicalSlots) return nullptr;
  int bufIdx = findCacheIdxForPhysLocked(phys);
  if (bufIdx >= 0) return polaroidGallery[bufIdx];
  if (!storageMgr.canRead()) return nullptr;
  const uint32_t curGen = galleryIndex.generation();
  if (polaroidFailedGen != curGen) {
    polaroidFailedMask = 0u;
    polaroidFailedGen = curGen;
  }
  if ((polaroidFailedMask & (1u << phys)) != 0u) return nullptr;
  bufIdx = allocCacheIdxForPhysLocked(phys);
  if (bufIdx < 0 || !polaroidGallery[bufIdx]) return nullptr;
  if (galleryIndex.loadPhysicalSlotVerified(galleryFs, phys, polaroidGallery[bufIdx])) {
    polaroidCacheTag[bufIdx] = {phys, galleryIndex.slotShotNum(phys), galleryIndex.slotPixelCrc(phys)};
    return polaroidGallery[bufIdx];
  }
  polaroidCacheTag[bufIdx] = PolaroidCacheTag{};
  polaroidFailedMask |= (1u << phys);
  return nullptr;
}

static aquarium::PolaroidMeta getPolaroidMeta(int newestSlot) {
  if (newestSlot < 0 || newestSlot >= PolaroidGalleryCap) return aquarium::PolaroidMeta{};
  aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 400u);
  if (!lk || !galleryIndex.canBrowse()) return aquarium::PolaroidMeta{};
  return galleryIndex.logicalPolaroidMeta(uint8_t(newestSlot));
}

// B18: Returns explicit bool indicating whether background Polaroid loader genuinely exited within timeout!
static bool stopAndWaitPolaroidBgLoader(uint32_t timeoutMs = 2500u) {
  if (!polaroidBgLoading.load(std::memory_order_acquire)) return true;
  polaroidBgStopReq.store(true, std::memory_order_release);
  return aquarium::waitForAtomicFlagClear(
      polaroidBgLoading, timeoutMs,
      []() { return millis(); },
      []() { feedWdt(); delay(12); });
}

// B18: Coordinated storage maintenance entry — stops background tasks & drains all active FFat leases!
// Returns false on timeout; caller MUST NOT unmount FFat when this returns false!
static bool enterStorageMaintenance(uint32_t timeoutMs = 3000u) {
  return storageCoord.beginMaintenance(
      timeoutMs,
      []() {
        polaroidBgStopReq.store(true, std::memory_order_release);
        audioBakerStopReq.store(true, std::memory_order_release);
      },
      []() {
        return polaroidBgLoading.load(std::memory_order_acquire) ||
               audioBakerRunning.load(std::memory_order_acquire) ||
               audioUploadActive.load(std::memory_order_acquire);
      },
      []() { return millis(); },
      []() { feedWdt(); delay(12); });
}

static void exitStorageMaintenance() {
  polaroidBgStopReq.store(false, std::memory_order_release);
  audioBakerStopReq.store(false, std::memory_order_release);
  storageCoord.endMaintenance();
}

static void polaroidLazyLoadTask(void *) {
  // v43.9.1 Core 0 idle-priority background Polaroid pixel pre-loader:
  // Acquires StorageAccessLease per slot & exits immediately when maintenance or stop is requested!
  while (audioBakerRunning.load(std::memory_order_acquire) &&
         !polaroidBgStopReq.load(std::memory_order_acquire)) {
    vTaskDelay(pdMS_TO_TICKS(40));
  }
  for (int w = 0; w < 15 && !polaroidBgStopReq.load(std::memory_order_acquire); ++w) {
    vTaskDelay(pdMS_TO_TICKS(40));
  }
  for (uint8_t logical = 0; logical < PolaroidGalleryCap; ++logical) {
    if (polaroidBgStopReq.load(std::memory_order_acquire) || !storageMgr.canRead()) break;
    {
      aquarium::StorageAccessLease lease(&storageCoord);
      if (!lease) break;
      aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 350u);
      if (lk && galleryIndex.canBrowse()) {
        if (logical >= galleryIndex.count()) break;
        const uint8_t phys = galleryIndex.physicalSlotAt(logical);
        if (phys < aquarium::GalleryPhysicalSlots && findCacheIdxForPhysLocked(phys) < 0) {
          const uint32_t curGen = galleryIndex.generation();
          if (polaroidFailedGen != curGen) {
            polaroidFailedMask = 0u;
            polaroidFailedGen = curGen;
          }
          if ((polaroidFailedMask & (1u << phys)) == 0u) {
            const int bufIdx = allocCacheIdxForPhysLocked(phys);
            if (bufIdx >= 0 && polaroidGallery[bufIdx]) {
              if (galleryIndex.loadPhysicalSlotVerified(galleryFs, phys, polaroidGallery[bufIdx])) {
                polaroidCacheTag[bufIdx] = {phys, galleryIndex.slotShotNum(phys), galleryIndex.slotPixelCrc(phys)};
              } else {
                polaroidCacheTag[bufIdx] = PolaroidCacheTag{};
                polaroidFailedMask |= (1u << phys);
              }
            }
          }
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(18));
  }
  polaroidBgLoading.store(false, std::memory_order_release);
  vTaskDelete(nullptr);
}

static void polaroidVerifyYield() {
  feedWdt();
  delay(1);
}

static const char *lastPolaroidSaveStage = "NONE";

static bool ensureAudioBakerIfNeeded() {
  if (audioBakerRunning.load(std::memory_order_acquire)) return true;
  if (storageCoord.isMaintenanceRequestedOrActive() ||
      !storageMgr.canAutoGenerateAssets() ||
      !audioStore.isReady() || audioStore.isPackBaked()) {
    return false;
  }
  audioBakerStopReq.store(false, std::memory_order_release);
  audioBakerRunning.store(true, std::memory_order_release);
  if (xTaskCreatePinnedToCore(audioBakerTask, "aq_abake", 4096, nullptr, 1, nullptr, 0) != pdPASS) {
    audioBakerRunning.store(false, std::memory_order_release);
    return false;
  }
  return true;
}

// Cooperatively pauses background audio pack baking during Polaroid I/O, Wi-Fi Portal, Phone Studio & OTA (<100ms),
// then automatically resumes baking remaining tracks once locks/Wi-Fi release!
struct ScopedAudioBakerPause {
  bool paused = false;
  bool restartOnExit = false;
  bool ready = true;
  explicit ScopedAudioBakerPause(uint32_t timeoutMs = 5000u) {
    (void)pauseNow(timeoutMs);
  }
  void requestRestartOnExit() { restartOnExit = true; }
  bool pauseNow(uint32_t timeoutMs = 5000u) {
    if (audioBakerRunning.load(std::memory_order_acquire)) {
      paused = true;
      audioBakerStopReq.store(true, std::memory_order_release);
      ready = aquarium::waitForAtomicFlagClear(
          audioBakerRunning, timeoutMs,
          []() { return millis(); },
          []() { feedWdt(); delay(10); });
    } else {
      ready = true;
    }
    return ready;
  }
  ~ScopedAudioBakerPause() {
    if (paused || restartOnExit) {
      audioBakerStopReq.store(false, std::memory_order_release);
      (void)ensureAudioBakerIfNeeded();
    }
  }
};

static void syncAirStoneAudioLevel() {
  const bool parkFgVisible = aquarium::park::parkIsForegroundVisible(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  audio.setAirStoneLevel((!parkFgVisible && scene.propEnabled(aquarium::Scene::PropAirStone)) ? scene.airStoneLevel() : 0);
}

static void resumeAquariumAudioState() {
  const bool parkFgVisible = aquarium::park::parkIsForegroundVisible(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  audio.resume(scene.isMuted());
  audio.setVolume(scene.volume());
  audio.setAmbientMode(scene.ambientMode());
  audio.setTheme(scene.theme());
  audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
  audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
  audio.setRainLevel(parkFgVisible ? 0.0f : scene.rainAudioLevel());
  audio.setSnowLevel(parkFgVisible ? 0.0f : scene.snowAudioLevel());
  audio.setWindLevel(parkFgVisible ? 0.0f : scene.windAudioLevel());
  audio.setWhalePresence(parkFgVisible ? 0.0f : scene.whaleAudioPresence());
  syncAirStoneAudioLevel();
}

// v43.9.1 (B03+B13+B14+B15): Transactional Polaroid save with streaming CRC32 read-back & CommitResult!
static aquarium::CommitResult savePolaroidSnapshot(const uint16_t *src, bool persistFlash = true) {
  if (!src || !persistFlash) {
    lastPolaroidSaveStage = "BAD_ARG";
    return aquarium::CommitResult::Failed;
  }
  // Pause background audio pack baker FIRST (exits in <100ms via cooperative stopReq) so tapping the
  // camera right after first-boot auto-format NEVER fails with "audio baker busy"!
  ScopedAudioBakerPause bakerPause(5000u);
  if (!bakerPause.ready) {
    lastPolaroidSaveStage = "BAKER_BUSY";
    Serial.println("aquarium polaroid save deferred: audio baker busy");
    return aquarium::CommitResult::Failed;
  }
  if (!storageMgr.canCreate(aquarium::GalleryFrameBytes)) {
    storageMgr.refreshSpace(ffatBackend);
  }
  if (!storageMgr.canCreate(aquarium::GalleryFrameBytes)) {
    lastPolaroidSaveStage = "NO_SPACE_OR_STATE";
    Serial.printf("aquarium polaroid save skipped: storage=%s free=%uKB\n",
                  aquarium::storageStateAscii(storageMgr.currentState()), unsigned(storageMgr.freeKb()));
    return aquarium::CommitResult::Failed;
  }
  aquarium::StorageAccessLease lease(&storageCoord);
  if (!lease) {
    lastPolaroidSaveStage = "MAINT_BUSY";
    Serial.println("aquarium polaroid save deferred: storage maintenance active");
    return aquarium::CommitResult::Failed;
  }
  waitLcdIdle();
  aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 2000u);
  if (!lk) {
    lastPolaroidSaveStage = "MUTEX_TIMEOUT";
    Serial.println("aquarium polaroid save failed: mutex timeout");
    return aquarium::CommitResult::Failed;
  }
  if (!galleryIndex.canSave()) {
    lastPolaroidSaveStage = "GALLERY_BLOCKED";
    Serial.printf("aquarium polaroid save blocked by gallery state=%s\n",
                  aquarium::galleryStateAscii(galleryIndex.galleryState()));
    return aquarium::CommitResult::Failed;
  }
  const uint16_t yy = rtcDate.valid() ? rtcDate.year : 0u;
  const uint8_t mo = rtcDate.valid() ? rtcDate.month : 0u;
  const uint8_t dd = rtcDate.valid() ? rtcDate.day : 0u;
  uint8_t newPhys = aquarium::GallerySlotNone;
  const auto res = galleryIndex.savePhotoTx(galleryFs, src, yy, mo, dd, &newPhys, &polaroidVerifyYield);
  if (res == aquarium::CommitResult::Indeterminate) {
    lastPolaroidSaveStage = "TX_INDET";
    resetPolaroidCacheLocked();
    storageMgr.enterRecoveryRequired("GALLERY_INDET");
    Serial.printf("aquarium polaroid save INDETERMINATE (preserved all files; gallery=%s)\n",
                  aquarium::galleryStateAscii(galleryIndex.galleryState()));
    return res;
  }
  if (res != aquarium::CommitResult::Success) {
    lastPolaroidSaveStage = "TX_FAIL";
    const auto failR = galleryIndex.lastFailReason();
    if (failR == aquarium::GalleryFailReason::WriteFailed ||
        failR == aquarium::GalleryFailReason::CrcMismatch ||
        failR == aquarium::GalleryFailReason::CommitFailed) {
      storageMgr.markWriteFailure(ffatBackend, "POL_SAVE_FAIL");
    } else {
      storageMgr.refreshSpace(ffatBackend);
    }
    galleryIndex.syncStoragePolicy(storageMgr);
    Serial.printf("aquarium polaroid save FAILED reason=%s (old gallery intact count=%u state=%s)\n",
                  aquarium::galleryFailReasonAscii(failR), unsigned(galleryIndex.count()),
                  aquarium::storageStateAscii(storageMgr.currentState()));
    return res;
  }
  lastPolaroidSaveStage = "OK";
  storageMgr.noteWriteSuccess(ffatBackend);
  galleryIndex.syncStoragePolicy(storageMgr);
  // Invalidate any cache slot whose (phys, shotNum, pixelCrc) is no longer referenced, then cache the fresh shot!
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (polaroidCacheTag[i].phys != aquarium::GallerySlotNone &&
        !isCacheTagValidForIndexLocked(i)) {
      polaroidCacheTag[i] = PolaroidCacheTag{};
    }
  }
  const int bufIdx = allocCacheIdxForPhysLocked(newPhys);
  if (bufIdx >= 0 && polaroidGallery[bufIdx]) {
    aquarium::fastCopyFrame(polaroidGallery[bufIdx], src, aquarium::W * aquarium::H * sizeof(uint16_t));
    polaroidCacheTag[bufIdx] = {newPhys, galleryIndex.slotShotNum(newPhys), galleryIndex.slotPixelCrc(newPhys)};
  }
  polaroidGalleryCount.store(galleryIndex.count(), std::memory_order_release);
  power.noteLoadBurst(millis(), 4500UL);
  Serial.printf("aquarium polaroid saved phys=%u count=%u shot=#%lu gen=%lu\n",
                unsigned(newPhys), unsigned(galleryIndex.count()),
                (unsigned long)galleryIndex.totalShots(), (unsigned long)galleryIndex.generation());
  return res;
}

// v43.9.1 (B03+B14+B16): Transactional O(1) delete — allowed in Ready AND LowSpace (if >=4KB+240B free for index!).
static aquarium::CommitResult deletePolaroidSlot(uint8_t newestSlot) {
  ScopedAudioBakerPause bakerPause(5000u);
  if (!bakerPause.ready) {
    Serial.println("aquarium polaroid delete deferred: audio baker busy");
    return aquarium::CommitResult::Failed;
  }
  if (!storageMgr.canCommitMetadata(aquarium::GalleryMetaBytes)) {
    Serial.printf("aquarium polaroid delete blocked: storage=%s free=%uKB\n",
                  aquarium::storageStateAscii(storageMgr.currentState()), unsigned(storageMgr.freeKb()));
    return aquarium::CommitResult::Failed;
  }
  aquarium::StorageAccessLease lease(&storageCoord);
  if (!lease) {
    Serial.println("aquarium polaroid delete deferred: storage maintenance active");
    return aquarium::CommitResult::Failed;
  }
  waitLcdIdle();
  aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1500u);
  if (!lk) {
    Serial.println("aquarium polaroid delete failed: mutex timeout");
    return aquarium::CommitResult::Failed;
  }
  if (!galleryIndex.canDelete() && !galleryIndex.canFreeSlotForRecovery()) {
    Serial.printf("aquarium polaroid delete blocked by gallery state=%s\n",
                  aquarium::galleryStateAscii(galleryIndex.galleryState()));
    return aquarium::CommitResult::Failed;
  }
  uint8_t removedPhys = aquarium::GallerySlotNone;
  const auto res = galleryIndex.deletePhotoTx(galleryFs, newestSlot, &removedPhys);
  if (res == aquarium::CommitResult::Indeterminate) {
    resetPolaroidCacheLocked();
    storageMgr.enterRecoveryRequired("GALLERY_DEL_INDET");
    Serial.printf("aquarium polaroid delete INDETERMINATE slot=%u (files preserved for recovery)\n",
                  unsigned(newestSlot));
    return res;
  }
  if (res != aquarium::CommitResult::Success) {
    const auto failR = galleryIndex.lastFailReason();
    if (failR == aquarium::GalleryFailReason::WriteFailed ||
        failR == aquarium::GalleryFailReason::CommitFailed) {
      storageMgr.markWriteFailure(ffatBackend, "POL_DEL_FAIL");
    } else {
      storageMgr.refreshSpace(ffatBackend);
    }
    Serial.printf("aquarium polaroid delete FAILED slot=%u reason=%s\n",
                  unsigned(newestSlot), aquarium::galleryFailReasonAscii(failR));
    return res;
  }
  storageMgr.noteWriteSuccess(ffatBackend);
  galleryIndex.syncStoragePolicy(storageMgr); // B24: Automatically restore Ready save permission if LowSpace cleared!
  for (int i = 0; i < PolaroidGalleryCap; ++i) {
    if (polaroidCacheTag[i].phys != aquarium::GallerySlotNone &&
        !isCacheTagValidForIndexLocked(i)) {
      polaroidCacheTag[i] = PolaroidCacheTag{};
    }
  }
  const uint8_t cnt = galleryIndex.count();
  polaroidGalleryCount.store(cnt, std::memory_order_release);
  if (cnt == 0u) {
    albumIdx = 0u;
    guide.setAlbumSlideshow(false);
  } else if (albumIdx >= cnt) {
    albumIdx = uint8_t(cnt - 1u);
  }
  Serial.printf("aquarium polaroid deleted phys=%u remaining=%u gen=%lu\n",
                unsigned(removedPhys), unsigned(cnt), (unsigned long)galleryIndex.generation());
  return res;
}

// Must be called ONLY while storage maintenance is active (or during single-threaded boot before tasks start)!
static bool reloadStorageSubsystemsLocked() {
  audio.stopJukeboxClip();
  audio.stopSfxClip();
  jukeLoaded = false;
  jukeAlarmLoaded = false;
  const auto recMode = storageMgr.recommendedRecoveryMode();
  lastAudioRecovery = aquarium::recoverAllAudioSlots(audioFs, recMode);
  audioDiag.noteRecoveryComplete(audioFs, lastAudioRecovery);
  Serial.printf("aquarium audio recovery mode=%s valid=%u bak=%u tmp=%u cleaned=%u pend_cln=%u fail=%u io=%d\n",
                recMode == aquarium::RecoveryMode::RepairAllowed ? "REPAIR"
                : (recMode == aquarium::RecoveryMode::DeleteOnly ? "DEL_ONLY" : "INSPECT"),
                unsigned(lastAudioRecovery.validSlots), unsigned(lastAudioRecovery.restoredFromBak),
                unsigned(lastAudioRecovery.promotedFromTmp), unsigned(lastAudioRecovery.cleanedTempFiles),
                unsigned(lastAudioRecovery.pendingCleanupMask),
                unsigned(lastAudioRecovery.failedRecoveries), lastAudioRecovery.hadIoError ? 1 : 0);
  audioStore.resetState();
  audioStore.begin(&storageMgr);
  audioPackReadyFlag.store(audioStore.isPackBaked(), std::memory_order_release);
  bool galleryOk = false;
  {
    aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1500u);
    if (lk) {
      resetPolaroidCacheLocked();
      galleryOk = galleryIndex.loadAndRecover(galleryFs, recMode);
      polaroidGalleryCount.store(galleryIndex.count(), std::memory_order_release);
    }
  }
  Serial.printf("aquarium gallery reload ok=%d state=%s health=%s count=%u bad=%u orphan=%u\n",
                galleryOk ? 1 : 0,
                aquarium::galleryStateAscii(galleryIndex.galleryState()),
                aquarium::galleryHealthAscii(galleryIndex.indexHealth()),
                unsigned(galleryIndex.count()), unsigned(galleryIndex.corruptPhotoCount()),
                unsigned(galleryIndex.orphanPhotoFileCount()));
  return storageMgr.canRead() && galleryOk;
}

// B18 + B19: Coordinated non-destructive remount (NEVER unmounts if background tasks time out!).
static aquarium::StorageInitOutcome performCoordinatedRemount() {
  if (!enterStorageMaintenance(3000u)) {
    storageMgr.noteMaintenanceBusy();
    Serial.println("aquarium storage remount aborted: active task wait timed out (FFat NOT unmounted)");
    return aquarium::StorageInitOutcome::BusyTimeout;
  }
  const bool ok = storageMgr.retryMount(ffatBackend, 2u);
  if (storageMgr.canRead()) {
    (void)reloadStorageSubsystemsLocked();
  } else {
    audioStore.resetState();
    audioPackReadyFlag.store(false, std::memory_order_release);
    aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1000u);
    if (lk) {
      resetPolaroidCacheLocked();
      galleryIndex.resetMemory();
      polaroidGalleryCount.store(0u, std::memory_order_release);
    }
  }
  exitStorageMaintenance();
  return ok ? aquarium::StorageInitOutcome::RemountOk : aquarium::StorageInitOutcome::Failed;
}

// B18 + B20: Non-destructive gallery + audio re-scan WITHOUT unmounting FFat!
static bool performCoordinatedStorageRescan() {
  if (!enterStorageMaintenance(3000u)) {
    storageMgr.noteMaintenanceBusy();
    Serial.println("aquarium storage rescan aborted: active task wait timed out");
    return false;
  }
  storageMgr.refreshSpace(ffatBackend);
  const bool ok = storageMgr.canRead() ? reloadStorageSubsystemsLocked() : false;
  exitStorageMaintenance();
  return ok;
}

// B18 + B19: Coordinated blank-partition initialization (preserves existing valid FS; refuses unmount on timeout!).
static aquarium::StorageInitOutcome performCoordinatedBlankInit(const char *confirmToken, bool allowStartBaker = true) {
  if (!enterStorageMaintenance(3000u)) {
    storageMgr.noteMaintenanceBusy();
    Serial.println("aquarium storage init aborted: active task wait timed out (FFat NOT unmounted)");
    return aquarium::StorageInitOutcome::BusyTimeout;
  }
  audio.stopJukeboxClip();
  audio.stopSfxClip();
  jukeLoaded = false;
  jukeAlarmLoaded = false;
  const auto out = storageMgr.initializeBlankStorage(ffatBackend, confirmToken);
  if (storageMgr.canRead()) {
    (void)reloadStorageSubsystemsLocked();
  }
  exitStorageMaintenance();
  if (allowStartBaker) {
    (void)ensureAudioBakerIfNeeded();
  }
  return out;
}

static aquarium::DeviceHealthSnapshot buildDeviceHealthSnapshot(uint32_t nowMs) {
  aquarium::DeviceHealthSnapshot h{};
  const auto pwr = power.status();
  const auto nvs = nvsTracker.stats();
  h.firmwareVersion = aquarium::FirmwareVersion;
  h.uptimeSec = monoClock.uptimeSec(nowMs);
  h.resetReason = aquarium::resetReasonName(static_cast<int>(esp_reset_reason()));
  h.perfValid = perfStats.valid();
  h.fpsCur = perfStats.current();
  h.fpsAvg = perfStats.average();
  h.fpsMin = perfStats.minimum();
  h.memValid = true;
  h.freeSramBytes = ESP.getFreeHeap();
  h.minFreeSramBytes = ESP.getMinFreeHeap();
  h.freePsramBytes = ESP.getFreePsram();
  h.fsSpaceValid = storageMgr.isMounted() && storageMgr.totalBytes() > 0u;
  h.storageState = storageMgr.currentState();
  h.fsReadable = storageMgr.canRead();
  h.fsWritable = storageMgr.isWritable();
  h.fsCanDelete = storageMgr.canDelete();
  h.fsTotalKb = storageMgr.totalKb();
  h.fsUsedKb = storageMgr.usedKb();
  h.fsFreeKb = storageMgr.freeKb();
  h.fsLastErr = storageMgr.lastErrorCode();
  h.fsLastRecovery = storageMgr.lastInitOutcome();
  h.galleryState = galleryIndex.galleryState();
  h.validPhotos = polaroidGalleryCount.load(std::memory_order_acquire);
  h.corruptPhotos = galleryIndex.corruptPhotoCount();
  h.uncertainPhotos = galleryIndex.uncertainPhotoCount();
  h.orphanPhotos = galleryIndex.orphanPhotoFileCount();
  h.indeterminateTx = galleryIndex.indeterminateCount();
  h.photoReadFails = galleryIndex.totalReadFailureCount();
  h.photoTransientFails = galleryIndex.transientReadFailureCount();
  h.galleryDeletePendingMask = galleryIndex.deleteCleanupPendingMask();
  h.galleryHealth = galleryIndex.indexHealth();
  h.galleryFailReason = galleryIndex.lastFailReason();
  h.gallerySaveStage = lastPolaroidSaveStage;
  h.hasLastNvsSave = nvs.hasLastSaveOk;
  h.lastNvsSaveUptimeSec = nvs.lastSaveOkUptimeSec;
  h.nvsSaveFails = nvs.saveFailCount;
  memcpy(h.nvsLastFailKey, nvs.lastFailKey, sizeof(h.nvsLastFailKey));
  h.batteryValid = pwr.batteryPresent || pwr.voltage >= 1.5f;
  h.batteryVoltage = pwr.voltage;
  h.batteryPercent = pwr.percent;
  h.usbPowered = pwr.usbPowered;
  h.wakePolicy = sleepCtrl.wakePolicy();
  h.lastWakeCause = sleepCtrl.lastWakeCause();
  h.customBgmMask = audioStore.customBgmMask();
  h.customAlarm = audioStore.hasCustomAlarm();
  h.customGreet = audioStore.hasCustomGreet();
  h.audioPackReady = audioPackReadyFlag.load(std::memory_order_acquire);
  h.audioBakerRunning = audioBakerRunning.load(std::memory_order_acquire);
  // B30: Live per-slot audio diagnostics (reflects latest upload/delete/recovery without FS scan on /health!)
  h.audioPendingMask = audioDiag.pendingRecoveryMask();
  h.audioPendingCleanupMask = audioDiag.pendingCleanupMask();
  h.audioCorruptMask = audioDiag.corruptMask();
  h.audioHadIoErr = audioDiag.hasAnyIoError();
  for (uint8_t si = 0u; si < 5u; ++si) {
    h.audioSlotStates[si] = audioDiag.slotState(static_cast<aquarium::AudioSlotId>(si));
  }
  h.audioUploadFails = audioDiag.totalUploadFailures();
  h.audioDeleteFails = audioDiag.totalDeleteFailures();
  h.audioRecoveryRuns = audioDiag.totalRecoveryRuns();
  h.imuDiag = imuRecovery.diag(pwr.ecoMode);
  const bool parkVisDiag = aquarium::park::parkIsForegroundVisible(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  aquarium::ImuRecoveryController::populateGameMotionDiag(
      h.imuDiag, parkVisDiag && park.motionGame(), park.imu, park.tilt.ready, park.tilt.unavailable);
  return h;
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
      lastLcdPushUs.store(aquarium::diffUs(micros(), t0), std::memory_order_release);
      xSemaphoreGive(lcdDoneSem);
    }
  }
}

static void waitLcdIdle() {
  if (!lcdAsyncReady) return;
  if (xSemaphoreTake(lcdDoneSem, portMAX_DELAY) == pdTRUE) {
    xSemaphoreGive(lcdDoneSem);
  }
}

static bool frameZeroCopySwap = false;
static uint32_t submitFrameAsync() {
  const uint32_t t0 = micros();
  if (lcdAsyncReady && presentFrame) {
    if (xSemaphoreTake(lcdDoneSem, portMAX_DELAY) == pdTRUE) {
      if (frameZeroCopySwap) {
        // Zero-copy 3-cycle pointer swap between two equal-speed PSRAM framebuffers (eliminates 4.04 ms memcpy every frame!).
        uint16_t *tmp = frame;
        frame = presentFrame;
        presentFrame = tmp;
      } else {
        aquarium::fastCopyFrame(presentFrame, frame, aquarium::W * aquarium::H * sizeof(uint16_t));
      }
      xSemaphoreGive(lcdStartSem);
      return aquarium::diffUs(micros(), t0);
    }
  }
  LCD_DrawLandscape(frame);
  const uint32_t dt = aquarium::diffUs(micros(), t0);
  lastLcdPushUs.store(dt, std::memory_order_release);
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
  perfStats.recordSample(diagFps);
  diagRenderMs = static_cast<uint16_t>((sampleFrames ? renderTotalUs / sampleFrames : 0) / 1000u);
  const uint32_t lcdUs = lastLcdPushUs.load(std::memory_order_acquire);
  diagSpiMs = static_cast<uint16_t>(lcdUs / 1000u);
  if (!guide.overlayOpen()) silentDiagProf = true;
  Serial.printf(
      "aquarium uptime_ms=%lu frames=%lu fps=%.2f render_avg_us=%lu "
      "lcd_sync_us=%lu lcd_spi_us=%lu async=%d work_p95_ms%s%lu heap=%u psram_free=%u touch=%s taps=%lu rtc_min=%d date=%04u-%02u-%02u days=%u temp=%d weather=%u imu_samples=%lu shakes=%lu accel=%.2f,%.2f,%.2f tilt=%.2f,%.2f fish=%u babies=%u sheltered=%u grass=%u peeking=%u quiet=%d muted=%d vol=%u ambient=%d theme=%u air=%u alarm=%d pomo=%u wonder=%u brightness=%u vbat=%.2fV pct=%d usb=%d pmode=%u\n",
      (unsigned long)nowMs, (unsigned long)totalFrames, sampleFrames * 1000.0 / elapsed,
      (unsigned long)(sampleFrames ? renderTotalUs / sampleFrames : 0),
      (unsigned long)(sampleFrames ? transferTotalUs / sampleFrames : 0),
      (unsigned long)lcdUs, lcdAsyncReady ? 1 : 0,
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
static aquarium::ArmedDeadlineMs suppressTouchDeadline{};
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
  static bool prevRawTouchPressed = false;
  if (resetRawTouchEdge) {
    prevRawTouchPressed = pressed;
    resetRawTouchEdge = false;
  }
  const bool freshTouchPress = pressed && !prevRawTouchPressed;
  prevRawTouchPressed = pressed;
  if (suppressTouchUntilRelease) {
    const uint32_t tNow = millis();
    if (pressed) {
      // Section 9.5: Never expire release-suppression while finger stays held past deadline!
      suppressReleaseSamples = 0;
      return;
    }
    if (++suppressReleaseSamples >= 3 || digitalRead(CST3530_INT_PIN) == HIGH ||
        !suppressTouchDeadline.isActive(tNow)) {
      suppressTouchUntilRelease = false;
      suppressReleaseSamples = 0;
      suppressTouchDeadline.clear();
      // B10 firmware audit: ALWAYS deliver real physical release to Park even after Park transitions to Closed!
      if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
    }
    return;
  }
  if (!pressed && !park.active() && park.needsTouchRelease()) {
    park.touch(false, 0, 0, scene);
  }
  const auto fgOwner = aquarium::park::resolveParkForeground(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  if (fgOwner != aquarium::park::ForegroundOwner::Aquarium) {
    static uint8_t released = 0;
    if (fgOwner == aquarium::park::ForegroundOwner::Park) {
      if (pressed) {
        released = 0;
      } else if (park.needsTouchRelease()) {
        bool fastRelease = false;
        if (digitalRead(CST3530_INT_PIN) == HIGH) {
          delay(3);
          if (digitalRead(CST3530_INT_PIN) == HIGH && Touch2_Read_Data()) {
            uint16_t rx2 = 0, ry2 = 0;
            uint8_t pts2 = 0;
            fastRelease = !Touch2_Get_XY(&rx2, &ry2, nullptr, &pts2, 1);
          }
        }
        if (!fastRelease && ++released < 3) return;
        released = 0;
      }
    } else {
      released = 0;
    }
    bool dismissedAlarm = false;
    const bool shutdownOverlay = power.status().shutdownHold > 0.01f;
    if (aquarium::park::dispatchParkForegroundTouch(
            park, scene, pressed, freshTouchPress, location.x, location.y,
            shutdownOverlay, dismissedAlarm)) {
      if (dismissedAlarm) {
        guide.cancel();
        dragGesture.cancel(scene);
        suppressTouchUntilRelease = true;
        suppressReleaseSamples = 0;
        suppressTouchDeadline.setAfter(millis(), 1500UL);
        Serial.println("aquarium sunrise alarm dismissed by touch");
        return;
      }
      if (fgOwner == aquarium::park::ForegroundOwner::Park) {
        flushPark();
        if (!park.active()) {
          released = 0;
          parkObscuredByAlarm = false;
          suppressTouchUntilRelease = true;
          suppressReleaseSamples = 0;
          suppressTouchDeadline.setAfter(millis(), 1500u);
        }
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
  if (guide.albumOpened()) {
    guide.setAlbumCountHint(polaroidGalleryCount.load(std::memory_order_acquire));
  }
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
  if (action == Action::OpenPark) {
    guide.close(); guide.cancel(); dragGesture.cancel(scene);
    scene.endStir(); parkConsecFails = 0u; parkObscuredByAlarm = false;
    if (!pressed && park.needsTouchRelease()) park.touch(false, 0, 0, scene);
    park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
    park.enter(); return;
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
    lastManualBrightAt.arm(nowMs);
    power.noteLoadBurst(nowMs, 4000UL);
    scene.setBrightnessNormalized(guide.sliderNormalized());
  } else if (action == Action::BrightnessSlideEnd) {
    lastManualBrightAt.arm(nowMs);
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
        (!lastVolCueAt.isArmed() || lastVolCueAt.hasElapsed(nowMs, 170UL))) {
      lastVolCueStep = volNow;
      lastVolCueAt.arm(nowMs);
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
  } else if (action == Action::CycleWakePolicy) {
    const auto wp = sleepCtrl.cycleWakePolicy();
    markSettingsNvsDirty(SetBitWakePol, nowMs);
    if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium wake_policy=%u(%s) flip_worst_ms=%u\n",
                  unsigned(static_cast<uint8_t>(wp)), aquarium::wakePolicyAscii(wp),
                  unsigned(aquarium::wakePolicyWorstCaseFlipLatencyMs(wp)));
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
    if (scene.ambientMode() == aquarium::AmbientMode::Jukebox && audioPackReadyFlag.load(std::memory_order_acquire)) {
      uint8_t startIdx = jukeTrackIdx;
      if (startIdx >= 3u && !audioStore.hasCustomBgmSlot(uint8_t(startIdx - 3u))) startIdx = 0u;
      loadJukeboxTrackNow(startIdx, true);
    }
    markSettingsNvsDirty(SetBitAmbPreset, nowMs);
    Serial.printf("aquarium amb_mode=%u muted=%d\n", static_cast<unsigned>(scene.ambientMode()), scene.isMuted());
  } else if (action == Action::NextJukeTrack) {
    jukeTrackIdx = audioStore.nextJukeboxTrackIndex(jukeTrackIdx);
    if (audioPackReadyFlag.load(std::memory_order_acquire)) {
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
    if (polaroidMutex.valid()) {
      aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 120u);
      if (lk) polaroidFailedMask = 0u;
    }
    guide.setAlbumCountHint(polaroidGalleryCount.load(std::memory_order_acquire));
    audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium polaroid album opened count=%u\n", unsigned(polaroidGalleryCount.load(std::memory_order_acquire)));
  } else if (action == Action::AlbumPrev) {
    const uint8_t gCnt = polaroidGalleryCount.load(std::memory_order_acquire);
    if (gCnt > 1u) {
      if (fadeFrame) {
        const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
        memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
        uiFadeStep = 1;
      }
      albumIdx = uint8_t((albumIdx + gCnt - 1u) % gCnt);
      albumSlideLastMs = nowMs;
      audio.play(aquarium::SoundEvent::TapWater);
    }
  } else if (action == Action::AlbumNext) {
    const uint8_t gCnt = polaroidGalleryCount.load(std::memory_order_acquire);
    if (gCnt > 1u) {
      if (fadeFrame) {
        const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
        memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
        uiFadeStep = 1;
      }
      albumIdx = uint8_t((albumIdx + 1u) % gCnt);
      albumSlideLastMs = nowMs;
      audio.play(aquarium::SoundEvent::TapWater);
    }
  } else if (action == Action::AlbumToggleSlideshow) {
    if (polaroidGalleryCount.load(std::memory_order_acquire) <= 1u) guide.setAlbumSlideshow(false);
    albumSlideLastMs = nowMs;
    audio.play(aquarium::SoundEvent::TapWater);
    Serial.printf("aquarium album slideshow=%d\n", guide.albumSlideshow() ? 1 : 0);
  } else if (action == Action::AlbumDelete) {
    if (polaroidGalleryCount.load(std::memory_order_acquire) == 0u) {
      guide.resetAlbumDelete();
    } else {
      const auto delRes = deletePolaroidSlot(albumIdx);
      if (delRes == aquarium::CommitResult::Success) {
        scene.setPolaroidTxNotice(aquarium::Scene::PolaroidTxNotice::DeletedOk);
        audio.play(aquarium::SoundEvent::TapWater);
      } else if (delRes == aquarium::CommitResult::Indeterminate) {
        scene.setPolaroidTxNotice(aquarium::Scene::PolaroidTxNotice::DeleteIndeterminate);
        audio.play(aquarium::SoundEvent::CrabShy);
      } else {
        scene.setPolaroidTxNotice(!galleryIndex.canDelete() && galleryIndex.count() > 0u
                                      ? aquarium::Scene::PolaroidTxNotice::AlbumRecovering
                                      : aquarium::Scene::PolaroidTxNotice::DeleteFailed);
        audio.play(aquarium::SoundEvent::CrabShy);
      }
    }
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
    lastManualBrightAt.arm(nowMs);
    scene.cycleBrightnessStep();
    markSettingsNvsDirty(SetBitBright, nowMs);
    Serial.printf("aquarium bright day=%u night=%u\n",
                  scene.dayBrightnessValue(), scene.nightBrightnessValue());
  } else if (action == Action::ToggleAutoDim) {
    scene.setAutoDim(!scene.isAutoDimEnabled());
    lastManualBrightAt.clear();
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
  } else if (action == Action::StorageRepairRetry) {
    const auto out = performCoordinatedRemount();
    guide.setStorageFault(!storageMgr.isMounted());
    if (storageMgr.isMounted()) {
      guide.close();
      scene.setPolaroidTxNotice(aquarium::Scene::PolaroidTxNotice::StorageRecovered);
      audio.play(aquarium::SoundEvent::TapWater);
      Serial.printf("aquarium on-device storage remount OK (outcome=%s free=%uKB)\n",
                    aquarium::storageInitOutcomeAscii(out), unsigned(storageMgr.freeKb()));
    } else {
      guide.armStorageRepairConfirm();
      audio.play(aquarium::SoundEvent::CrabShy);
      Serial.printf("aquarium on-device storage remount failed (%s); armed 2nd-tap blank init confirm\n",
                    aquarium::storageInitOutcomeAscii(out));
    }
  } else if (action == Action::StorageRepairFormat) {
    const auto out = performCoordinatedBlankInit(aquarium::StorageFormatConfirmToken);
    guide.setStorageFault(!storageMgr.isMounted());
    if (storageMgr.isMounted()) {
      scene.setPolaroidTxNotice(aquarium::Scene::PolaroidTxNotice::StorageRecovered);
      audio.play(aquarium::SoundEvent::TapWater);
      Serial.printf("aquarium on-device storage init OK (outcome=%s free=%uKB)\n",
                    aquarium::storageInitOutcomeAscii(out), unsigned(storageMgr.freeKb()));
    } else {
      scene.setPolaroidTxNotice(aquarium::Scene::PolaroidTxNotice::StorageNotReady);
      audio.play(aquarium::SoundEvent::CrabShy);
      Serial.printf("aquarium on-device storage init failed (outcome=%s state=%s)\n",
                    aquarium::storageInitOutcomeAscii(out), aquarium::storageStateAscii(storageMgr.currentState()));
    }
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
      lastClockMs = millis();
      clockSync.onManualTimeOnly(h, m, 0, lastClockMs, ok);
      savedLastClockMin = rtcMinutes;
      park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
      if (progressReady && rtcMinutes >= 0) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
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
      Serial.printf("touch landscape=%d,%d feeding=tap pellets=%u\n", point.x, point.y, pellets);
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
    sleepCtrl.setWakePolicy(aquarium::sanitizeWakePolicy(progressStore.getUChar("wake_pol", 1)));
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
    park.purpleThemeOff = progressStore.getBool("park_blue", false);
    park.universalFoodOff = progressStore.getBool("park_unioff", false);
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
  aquarium::GrowthRecord grRec{};
  bool loadedGrowth = false;
  if (progressStore.getBytesLength("growth_v1") == sizeof(grRec) &&
      progressStore.getBytes("growth_v1", grRec, sizeof(grRec)) == sizeof(grRec)) {
    loadedGrowth = aquarium::restoreGrowth(scene, grRec);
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
  if (!loadedGrowth && okProg) {
    scene.seedGrowthFromLegacyAffection();
  }
  prevUnlockedHidden = scene.unlockedHidden;
  pendingDiscoverySpecies = -1;
  return okProg;
}

// v43.9 (B09): Record immediate/direct NVS write outcomes and mark fallback dirty bits on failure.
static void noteDirectNvsWrite(bool ok, const char *key, uint32_t fallbackSetBit = 0u) {
  const uint32_t nowMs = millis();
  if (!ok) {
    if (fallbackSetBit != 0u) nvsTracker.markSettingDirty(fallbackSetBit, nowMs);
    nvsTracker.noteFlushOutcome(false, nowMs, monoClock.uptimeSec(nowMs), key);
    Serial.printf("aquarium nvs direct write FAILED key=%s\n", key ? key : "?");
  }
}

// v43.9 (B09): Verified NVS settings flush — checks every write, retains failed dirty bits, and backs off on error!
__attribute__((noinline))
static bool flushSettingsNvsIfDue(uint32_t nowMs, bool force) {
  const uint32_t m = nvsTracker.pendingSettingsMask();
  if (!progressReady || m == 0u) return (m == 0u);
  if (!force && !nvsTracker.shouldFlushSettings(nowMs, 1500u)) return true;

  bool allOk = true;
  const char *firstFail = nullptr;
  auto trackBit = [&](uint32_t bit, bool ok, const char *keyName) {
    if (!nvsTracker.recordSettingWrite(bit, ok, keyName)) {
      allOk = false;
      if (!firstFail) firstFail = keyName;
    }
  };
  if (m & SetBitBright) {
    const bool ok = (progressStore.putUChar("day_bright", scene.dayBrightnessValue()) == 1u) &&
                    (progressStore.putUChar("night_bright", scene.nightBrightnessValue()) == 1u);
    trackBit(SetBitBright, ok, "bright");
  }
  if (m & SetBitVolMute) {
    const bool ok = (progressStore.putBool("muted", scene.isManualMuted()) == 1u) &&
                    (progressStore.putUChar("volume", scene.storedVolume()) == 1u);
    trackBit(SetBitVolMute, ok, "vol_mute");
  }
  if (m & SetBitQuiet) {
    trackBit(SetBitQuiet, progressStore.putBool("quiet", scene.isQuiet()) == 1u, "quiet");
  }
  if (m & SetBitAmbPreset) {
    const bool ok = (progressStore.putBool("ambient", scene.isAmbientSound()) == 1u) &&
                    (progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode())) == 1u) &&
                    (progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset())) == 1u);
    trackBit(SetBitAmbPreset, ok, "amb_preset");
  }
  if (m & SetBitPureView) {
    trackBit(SetBitPureView, progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView())) == 1u, "pure_view");
  }
  if (m & SetBitClockSty) {
    trackBit(SetBitClockSty, progressStore.putUChar("clock_sty", static_cast<uint8_t>(scene.bigClockStyle())) == 1u, "clock_sty");
  }
  if (m & SetBitGlassMist) {
    trackBit(SetBitGlassMist, progressStore.putBool("glass_mist", scene.isGlassMistEnabled()) == 1u, "glass_mist");
  }
  if (m & SetBitHydrate) {
    trackBit(SetBitHydrate, progressStore.putUChar("hydrate_m", scene.hydrateMinutes()) == 1u, "hydrate_m");
  }
  if (m & SetBitAutoDim) {
    trackBit(SetBitAutoDim, progressStore.putBool("auto_dim", scene.isAutoDimEnabled()) == 1u, "auto_dim");
  }
  if (m & SetBitAlarm) {
    const bool ok = (progressStore.putBool("alarm_on", scene.isAlarmEnabled()) == 1u) &&
                    (progressStore.putUShort("alarm_hm", static_cast<uint16_t>(scene.alarmMinutesOfDay())) == sizeof(uint16_t));
    trackBit(SetBitAlarm, ok, "alarm");
  }
  if (m & SetBitAutoDay) {
    trackBit(SetBitAutoDay, progressStore.putBool("auto_day", scene.isAutoDayNight()) == 1u, "auto_day");
  }
  if (m & SetBitShowClock) {
    trackBit(SetBitShowClock, progressStore.putBool("show_clock", scene.isBubbleClockShown()) == 1u, "show_clock");
  }
  if (m & SetBitHrChime) {
    trackBit(SetBitHrChime, progressStore.putBool("hr_chime", scene.isHourlyChimeEnabled()) == 1u, "hr_chime");
  }
  if (m & SetBitAutoSleep) {
    trackBit(SetBitAutoSleep, progressStore.putUChar("auto_sleep", scene.autoSleepMinutes()) == 1u, "auto_sleep");
  }
  if (m & SetBitTheme) {
    trackBit(SetBitTheme, progressStore.putUChar("theme", static_cast<uint8_t>(scene.theme())) == 1u, "theme");
  }
  if (m & SetBitAirMode) {
    trackBit(SetBitAirMode, progressStore.putUChar("air_m", scene.airStoneLevel()) == 1u, "air_m");
  }
  if (m & SetBitWxMode) {
    trackBit(SetBitWxMode, progressStore.putUChar("wx_mode", static_cast<uint8_t>(scene.weatherOverride())) == 1u, "wx_mode");
  }
  if (m & SetBitWakePol) {
    trackBit(SetBitWakePol, progressStore.putUChar("wake_pol", static_cast<uint8_t>(sleepCtrl.wakePolicy())) == 1u, "wake_pol");
  }
  nvsTracker.noteFlushOutcome(allOk, nowMs, monoClock.uptimeSec(nowMs), firstFail);
  if (!allOk) {
    Serial.printf("aquarium NVS settings save partial failure key=%s pending=0x%lx fails=%lu\n",
                  firstFail ? firstFail : "?", (unsigned long)nvsTracker.pendingSettingsMask(),
                  (unsigned long)nvsTracker.stats().saveFailCount);
  }
  return allOk;
}

__attribute__((noinline))
static bool saveProgressIfDue(uint32_t now, bool force = false, bool criticalShutdown = false) {
  const bool urgentDirty = progressDirty || guidePageDirty || scene.wonderDirty || scene.statsDirty ||
                           scene.layoutDirty || scene.sceneryDirty || scene.lastFedDirty || scene.lastPearlDirty ||
                           scene.digestStampDirty || scene.pinnedDirty || scene.dailyGoalsDirty || scene.hatsDirty ||
                           scene.bottleNotesDirty || scene.nicknamesDirty || scene.badgesDirty || scene.ecoDirty ||
                           scene.nightlightToneDirty || scene.focusWeekDirty ||
                           (scene.collectionDirty && (scene.unlockedHidden != prevUnlockedHidden || scene.customRoster));
  if (!progressReady || (!urgentDirty && !scene.collectionDirty && !scene.growthDirty)) return true;
  if (!force && nvsTracker.isInBackoff(now)) return false;
  // Purely passive background affection ticks debounce to 60s (eliminates 10s NVS Flash write stalls while still flushing immediately on shutdown/sleep/unlock!).
  const uint32_t minInterval = urgentDirty ? 10000UL : 60000UL;
  if (!force && !aquarium::elapsedMs(now, lastSaveMs, minInterval)) return true;
  // Defer non-critical NVS flash writes while fish are actively chasing pellets (eliminates mid-feeding SPI stall!).
  if (!force && scene.hasActiveFood() && !aquarium::elapsedMs(now, lastSaveMs, 30000UL)) return true;
  lastSaveMs = now;
  const uint32_t saveStartMs = millis();
  auto hasBudget = [&]() -> bool {
    return !force || aquarium::NvsPersistenceTracker::withinShutdownBudget(saveStartMs, millis(), criticalShutdown);
  };
  bool anyWrite = false;
  bool allOk = true;
  const char *firstFail = nullptr;
  auto noteRec = [&](bool ok, const char *keyName) {
    anyWrite = true;
    if (!ok) {
      allOk = false;
      if (!firstFail) firstFail = keyName;
    }
  };
  if (guidePageDirty && hasBudget()) {
    const unsigned curPage = guide.page();
    const bool ok = (curPage == savedGuidePage) || (progressStore.putUInt("guide_page", curPage) == sizeof(uint32_t));
    noteRec(ok, "guide_page");
    if (ok) {
      savedGuidePage = curPage;
      guidePageDirty = false;
    }
  }
  if (progressDirty && hasBudget()) {
    aquarium::ProgressRecord record;
    aquarium::encodeProgress(scene, record);
    const bool ok = progressStore.putBytes("progress", record, sizeof(record)) == sizeof(record);
    noteRec(ok, "progress");
    if (ok) {
      progressDirty = false;
      Serial.printf("aquarium progress saved meals=%lu\n", (unsigned long)scene.meals);
    } else {
      Serial.println("aquarium progress save failed");
    }
  }
  if (scene.collectionDirty && hasBudget()) {
    aquarium::CollectionRecord collection;
    aquarium::encodeCollection(scene, collection);
    const bool ok = progressStore.putBytes("collection", collection, sizeof(collection)) == sizeof(collection);
    noteRec(ok, "collection");
    if (ok) {
      scene.collectionDirty = false;
      Serial.printf("aquarium collection saved unlocked=0x%x custom=%d\n",
                    scene.unlockedHidden, scene.customRoster);
    }
  }
  if (scene.wonderDirty && hasBudget()) {
    aquarium::WonderRecord wrec;
    aquarium::encodeWonders(scene, wrec);
    const bool ok = progressStore.putBytes("wonders", wrec, sizeof(wrec)) == sizeof(wrec);
    noteRec(ok, "wonders");
    if (ok) {
      scene.wonderDirty = false;
      Serial.printf("aquarium wonders saved charms=0x%x eq=%u\n", scene.unlockedCharms, scene.equippedCharm);
    }
  }
  if (scene.statsDirty && hasBudget()) {
    aquarium::StatsRecord srec;
    aquarium::encodeStats(scene, srec);
    const bool sOk = progressStore.putBytes("stats", srec, sizeof(srec)) == sizeof(srec);
    const bool mOk = progressStore.putUInt("f_tot_m", scene.totalFocusMinutes) == sizeof(uint32_t);
    const bool cOk = progressStore.putUShort("f_tod_c", scene.todayFocusCount) == sizeof(uint16_t);
    const bool dOk = progressStore.putUInt("f_tod_d", scene.todayFocusDate) == sizeof(uint32_t);
    const bool ok = sOk && mOk && cOk && dOk;
    noteRec(ok, "stats");
    if (ok) {
      scene.statsDirty = false;
      Serial.printf("aquarium stats saved days=%u meals=%lu focus=%lu clean=%lu\n",
                    unsigned(scene.companionDays), (unsigned long)scene.meals,
                    (unsigned long)scene.focusSessions, (unsigned long)scene.mistCleans);
    }
  }
  if (scene.lastFedDirty && scene.lastFedDate() >= 20240101u && hasBudget()) {
    const bool ok = progressStore.putUInt("last_fed_d", scene.lastFedDate()) == sizeof(uint32_t);
    noteRec(ok, "last_fed_d");
    if (ok) scene.lastFedDirty = false;
  }
  if (scene.lastPearlDirty && scene.lastPearlDate() >= 20240101u && hasBudget()) {
    const bool ok = progressStore.putUInt("last_pearl_d", scene.lastPearlDate()) == sizeof(uint32_t);
    noteRec(ok, "last_pearl_d");
    if (ok) scene.lastPearlDirty = false;
  }
  if (scene.digestStampDirty && scene.digestDate() >= 20240101u && scene.digestMinutes() >= 0 && hasBudget()) {
    const bool dOk = progressStore.putUInt("dig_d", scene.digestDate()) == sizeof(uint32_t);
    const bool mOk = progressStore.putShort("dig_m", scene.digestMinutes()) == sizeof(int16_t);
    noteRec(dOk && mOk, "digest");
    if (dOk && mOk) scene.digestStampDirty = false;
  }
  if (scene.layoutDirty && hasBudget()) {
    aquarium::LayoutRecord lrec;
    aquarium::encodeLayout(scene, lrec);
    const bool lOk = progressStore.putBytes("layout", lrec, sizeof(lrec)) == sizeof(lrec);
    const bool cOk = progressStore.putShort("chest_x", static_cast<int16_t>(scene.chestPositionX() + 0.5f)) == sizeof(int16_t);
    const bool aOk = progressStore.putShort("air_x", static_cast<int16_t>(scene.airStonePositionX() + 0.5f)) == sizeof(int16_t);
    const bool mOk = progressStore.putUChar("air_m", scene.airStoneLevel()) == 1u;
    const bool ok = lOk && cOk && aOk && mOk;
    noteRec(ok, "layout");
    if (ok) {
      scene.layoutDirty = false;
      Serial.printf("aquarium layout saved cave=%d clam=%.0f anem=%.0f chest=%.0f air=%.0f\n",
                    scene.cavePositionX(), scene.clamPositionX(), scene.anemonePositionX(),
                    scene.chestPositionX(), scene.airStonePositionX());
    }
  }
  if (scene.pinnedDirty && hasBudget()) {
    const bool ok = progressStore.putUInt("pinned_mask", scene.pinnedMask()) == sizeof(uint32_t);
    noteRec(ok, "pinned_mask");
    if (ok) scene.pinnedDirty = false;
  }
  if (scene.dailyGoalsDirty && hasBudget()) {
    const bool dOk = progressStore.putUInt("dg_date", scene.dailyGoalDate()) == sizeof(uint32_t);
    const bool mOk = progressStore.putUChar("dg_mask", scene.dailyGoalMask()) == 1u;
    noteRec(dOk && mOk, "daily_goals");
    if (dOk && mOk) scene.dailyGoalsDirty = false;
  }
  if (scene.hatsDirty && hasBudget()) {
    noteRec(saveHatsNow(), "hats");
  }
  if (scene.bottleNotesDirty && hasBudget()) {
    noteRec(saveBottleNotesNow(), "bnotes");
  }
  if (scene.nicknamesDirty && hasBudget()) {
    noteRec(saveFishNicknamesNow(), "fnames");
  }
  if (scene.badgesDirty && hasBudget()) {
    const bool bOk = progressStore.putUChar("badges_m", scene.milestoneBadgesMask()) == 1u;
    const bool wOk = progressStore.putUShort("wishes_c", scene.starWishCount()) == sizeof(uint16_t);
    noteRec(bOk && wOk, "badges");
    if (bOk && wOk) scene.badgesDirty = false;
  }
  if (scene.ecoDirty && hasBudget()) {
    aquarium::EcoRecord erec{};
    aquarium::encodeEco(scene, erec);
    const bool ok = progressStore.putBytes("eco_v1", erec, sizeof(erec)) == sizeof(erec);
    noteRec(ok, "eco_v1");
    if (ok) scene.ecoDirty = false;
  }
  if (scene.growthDirty && hasBudget()) {
    aquarium::GrowthRecord grec{};
    aquarium::encodeGrowth(scene, grec);
    const bool ok = progressStore.putBytes("growth_v1", grec, sizeof(grec)) == sizeof(grec);
    noteRec(ok, "growth_v1");
    if (ok) scene.growthDirty = false;
  }
  if (scene.nightlightToneDirty && hasBudget()) {
    const bool ok = progressStore.putUChar("nl_tone", scene.nightlightColorTone()) == 1u;
    noteRec(ok, "nl_tone");
    if (ok) scene.nightlightToneDirty = false;
  }
  if (scene.focusWeekDirty && hasBudget()) {
    aquarium::FocusWeekRecord fwRec{};
    aquarium::encodeFocusWeek(scene, fwRec);
    const bool ok = progressStore.putBytes("focus_7d", fwRec, sizeof(fwRec)) == sizeof(fwRec);
    noteRec(ok, "focus_7d");
    if (ok) scene.focusWeekDirty = false;
  }
  if (scene.sceneryDirty && hasBudget()) {
    aquarium::SceneryStateRecord scnRec{};
    aquarium::encodeSceneryState(scene, scnRec);
    const bool ok = progressStore.putBytes("scenery", scnRec, sizeof(scnRec)) == sizeof(scnRec);
    noteRec(ok, "scenery");
    if (ok) scene.sceneryDirty = false;
  }
  if (anyWrite) {
    nvsTracker.noteFlushOutcome(allOk, now, monoClock.uptimeSec(now), firstFail);
    if (!allOk) {
      Serial.printf("aquarium NVS progress save partial failure key=%s fails=%lu\n",
                    firstFail ? firstFail : "?", (unsigned long)nvsTracker.stats().saveFailCount);
    }
  }
  return allOk;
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
    lastClockMs = millis();
    if (clockSync.onExplicitDateTimeSync(aquarium::park::TimeSource::NetworkTrusted,
                                         res.year, res.month, res.day,
                                         res.hour, res.minute, res.second, lastClockMs, ok)) {
      savedLastClockMin = rtcMinutes;
      bootSyncSucceededTime = true;
      park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
      if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
      scene.applyCalendarDate(rtcDate);
      syncAirStoneAudioLevel();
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
  bgNetMinStack.store(uxTaskGetStackHighWaterMark(nullptr), std::memory_order_release);
  bgNetSyncDone.store(true, std::memory_order_release);
  bgNetSyncRunning.store(false, std::memory_order_release);
  vTaskDelete(nullptr);
}

static bool startBackgroundNetSync(uint32_t timeoutMs = 9500) {
  if (bgNetSyncRunning.load(std::memory_order_acquire) || (!wifiSsid[0] && !wifiSsid2[0])) return false;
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
  bgNetSyncCancel.store(false, std::memory_order_release);
  bgNetSyncDone.store(false, std::memory_order_release);
  bgNetSyncRunning.store(true, std::memory_order_release);
  lastNetSyncMs = millis();
  // Priority 0 (tskIDLE_PRIORITY) on Core 0 so Wi-Fi scan/HTTP NEVER preempts priority-2 audio or LCD SPI!
  if (xTaskCreatePinnedToCore(bgNetSyncTask, "aq_netsync", 7168, nullptr, tskIDLE_PRIORITY, nullptr, 0) != pdPASS) {
    bgNetSyncRunning.store(false, std::memory_order_release);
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
  if (!bgNetSyncRunning.load(std::memory_order_acquire)) return;
  bgNetSyncCancel.store(true, std::memory_order_release);
  const uint32_t t0 = millis();
  while (bgNetSyncRunning.load(std::memory_order_acquire) && !aquarium::elapsedMs(millis(), t0, maxWaitMs)) {
    feedWdt();
    if (tickCb) tickCb();
    delay(20);
  }
  if (!bgNetSyncRunning.load(std::memory_order_acquire)) bgNetSyncDone.store(false, std::memory_order_release);
}

static void pollBackgroundNetSync() {
  if (!bgNetSyncDone.exchange(false, std::memory_order_acq_rel)) return;
  const auto res = bgNetSyncResult;
  const bool usedBak = bgNetUsedBackup;
  Serial.printf("aquarium bg net sync finished connected=%d bak=%d time=%d(%s) weather=%d stack_hwm=%u heap=%u\n",
                res.connected ? 1 : 0, usedBak ? 1 : 0, res.hasTime ? 1 : 0,
                res.timeFromHttpDate ? "http" : "ntp", res.hasWeather ? 1 : 0,
                unsigned(bgNetMinStack.load(std::memory_order_acquire)), unsigned(ESP.getFreeHeap()));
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
  ScopedAudioBakerPause bakerPause(3000u);
  Serial.printf("aquarium net sync starting ssid=%s bak=%s interactive=%d\n",
                wifiSsid[0] ? wifiSsid : "-", wifiSsid2[0] ? wifiSsid2 : "-", interactive ? 1 : 0);
  waitLcdIdle();
  audio.stop();
  releaseHotSramCaches();
  static aquarium::ArmedTimestampMs lastOverlayAt{};
  static float overlayTime = 0.0f;
  overlayTime = scene.time;
  lastOverlayAt.clear();
  const auto tickUi = []() {
    feedWdt();
    const uint32_t now = millis();
    if (frame && (!lastOverlayAt.isArmed() || lastOverlayAt.hasElapsed(now, 60u))) {
      lastOverlayAt.arm(now);
      overlayTime += 0.06f;
      aquarium::drawSyncingOverlay(frame, overlayTime);
      LCD_DrawLandscape(frame);
    }
  };
  if (interactive) tickUi();
  void (*uiCb)() = static_cast<void (*)()>(tickUi);
  aquarium::NetSyncResult res{};
  bool usedBak = false;
  if (bgNetSyncRunning.load(std::memory_order_acquire) && !bgNetSyncCancel.load(std::memory_order_acquire) &&
      strcmp(bgNetSsid, wifiSsid) == 0 && strcmp(bgNetPass, wifiPass) == 0 &&
      strcmp(bgNetSsid2, wifiSsid2) == 0 && strcmp(bgNetPass2, wifiPass2) == 0) {
    // Reuse the in-flight background sync cleanly with a bounded timeout instead of spawning a second Wi-Fi session.
    const bool done = aquarium::waitForAtomicFlagClear(
        bgNetSyncRunning, 20000u,
        []() { return millis(); },
        [&]() { if (uiCb) uiCb(); delay(20); });
    if (done) {
      bgNetSyncDone.store(false, std::memory_order_release);
      res = bgNetSyncResult;
      usedBak = bgNetUsedBackup;
    } else {
      cancelAndWaitBgNetSync(3000u, uiCb);
    }
  } else {
    cancelAndWaitBgNetSync(5000, uiCb);
    res = aquarium::syncNtpAndWeatherDual(wifiSsid, wifiPass, wifiSsid2, wifiPass2, uiCb,
                                          interactive ? 11000 : 9500, nullptr, &usedBak, savedTzOffsetSec);
  }
  resumeAquariumAudioState();
  if (interactive) guide.close();
  applyNetworkSyncResult(res, interactive, usedBak);
  allocHotSramCaches();
  motion.resetForWake(false);
  smoothTiltX = smoothTiltY = 0.0f;
  scene.resetWaterMotion();
  lastFrameUs = micros();
}

static void executeSafeShutdown(const char *reason, bool silent = false);

__attribute__((noinline))
static void performWifiPortal() {
  pendingWifiPortal = false;
  restoreActiveCpuClock();
  ScopedAudioBakerPause bakerPause(4000u);
  Serial.println("aquarium starting SoftAP Wi-Fi portal: Aquarium-WiFi (192.168.4.1)");
  waitLcdIdle();
  audio.stop();
  releaseHotSramCaches();
  guide.close();
  static uint32_t portalStartMs = 0;
  static aquarium::ArmedTimestampMs lastPortalDrawAt{};
  static float portalAnim = 0.0f;
  static bool portalShutdownReq = false;
  portalStartMs = millis();
  lastPortalDrawAt.clear();
  portalAnim = scene.time;
  portalShutdownReq = false;
  const auto tickPortal = []() {
    feedWdt();
    const uint32_t now = millis();
    if (frame && (!lastPortalDrawAt.isArmed() || lastPortalDrawAt.hasElapsed(now, 80u))) {
      lastPortalDrawAt.arm(now);
      portalAnim += 0.08f;
      aquarium::drawWifiPortalOverlay(frame, portalAnim);
      const float hold = power.status().shutdownHold;
      if (hold > 0.01f) aquarium::drawPowerHoldOverlay(frame, hold);
      LCD_DrawLandscape(frame);
    }
  };
  const auto checkCancel = []() -> bool {
    const uint32_t now = millis();
    const auto pev = power.update(now);
    if (pev == aquarium::PowerEvent::RequestShutdown) {
      portalShutdownReq = true;
      return true;
    }
    if (pev == aquarium::PowerEvent::ToggleScreen) return true;
    if (!touchReady || !aquarium::elapsedMs(now, portalStartMs, 750u)) return false;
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
  if (saved && newSsid[0]) {
    aquarium::rotateDualWifiCredentials(wifiSsid, sizeof(wifiSsid), wifiPass, sizeof(wifiPass),
                                        wifiSsid2, wifiPass2, newSsid, newPass);
    if (progressReady) {
      const bool wOk = (progressStore.putString("wifi_ssid", wifiSsid) > 0u) &&
                       (wifiPass[0] == '\0' ? (progressStore.putString("wifi_pass", "") == 0u || progressStore.isKey("wifi_pass")) : (progressStore.putString("wifi_pass", wifiPass) > 0u)) &&
                       (wifiSsid2[0] == '\0' || progressStore.putString("wifi_ssid2", wifiSsid2) > 0u) &&
                       (wifiPass2[0] == '\0' || progressStore.putString("wifi_pass2", wifiPass2) > 0u);
      if (!wOk) nvsTracker.noteFlushOutcome(false, millis(), monoClock.uptimeSec(millis()), "wifi_cfg");
    }
    scene.setNetworkInfo(wifiSsid, -1);
    Serial.printf("aquarium portal saved wifi ssid=%s bak=%s (pass len=%u)\n",
                  wifiSsid, wifiSsid2[0] ? wifiSsid2 : "-", unsigned(strlen(wifiPass)));
    if (!portalShutdownReq) {
      pendingNetSync = true;
      netSyncInteractive = true;
    }
  } else {
    Serial.println("aquarium Wi-Fi portal closed without saving");
  }
  if (portalShutdownReq) {
    Serial.println("aquarium Wi-Fi portal closed -> long-press shutdown");
    executeSafeShutdown("long_press_portal");
    lastFrameUs = micros();
    return;
  }
  resumeAquariumAudioState();
  allocHotSramCaches();
  motion.resetForWake(false);
  smoothTiltX = smoothTiltY = 0.0f;
  scene.resetWaterMotion();
  lastActivityMs = millis();
  lastFrameUs = micros();
}

static bool saveHatsNow() {
  if (!progressReady) return false;
  const bool hatsOk = progressStore.putBytes("hats", scene.allSpeciesHats(), aquarium::TotalSpeciesCount) == aquarium::TotalSpeciesCount;
  const bool crabOk = progressStore.putUChar("crab_hat", scene.crabHat()) == 1u;
  if (hatsOk && crabOk) {
    scene.hatsDirty = false;
    return true;
  }
  nvsTracker.noteFlushOutcome(false, millis(), monoClock.uptimeSec(millis()), "hats");
  return false;
}

static bool saveBottleNotesNow() {
  if (!progressReady) return false;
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
  if (allOk) {
    scene.bottleNotesDirty = false;
    return true;
  }
  nvsTracker.noteFlushOutcome(false, millis(), monoClock.uptimeSec(millis()), "bnotes");
  return false;
}

static bool saveFishNicknamesNow() {
  if (!progressReady) return false;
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
  if (allOk) {
    scene.nicknamesDirty = false;
    return true;
  }
  nvsTracker.noteFlushOutcome(false, millis(), monoClock.uptimeSec(millis()), "fnames");
  return false;
}

static bool flushAllStateNow(bool criticalBattery = false);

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
    if (progressReady) noteDirectNvsWrite(progressStore.putUChar("air_m", scene.airStoneLevel()) == 1u, "air_m", SetBitAirMode);
  } else if (remoteCmd == "snap") {
    scene.triggerInstantSnap();
  } else if (remoteCmd == "theme" && remoteId >= 0 && remoteId < aquarium::TankThemeCount) {
    scene.setTheme(static_cast<aquarium::TankTheme>(remoteId));
    if (progressReady) {
      const bool ok = (progressStore.putUChar("theme", uint8_t(remoteId)) == 1u) &&
                      (progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset())) == 1u);
      noteDirectNvsWrite(ok, "theme", SetBitTheme | SetBitAmbPreset);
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
    if (progressReady) noteDirectNvsWrite(progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView())) == 1u, "pure_view", SetBitPureView);
  } else if (remoteCmd == "nltone") {
    scene.setPureView(aquarium::PureViewMode::Nightlight);
    scene.cycleNightlightColorTone();
    if (progressReady) {
      noteDirectNvsWrite(progressStore.putUChar("pure_view", static_cast<uint8_t>(scene.pureView())) == 1u, "pure_view", SetBitPureView);
      if (progressStore.putUChar("nl_tone", scene.nightlightColorTone()) == 1u) {
        scene.nightlightToneDirty = false;
      } else {
        noteDirectNvsWrite(false, "nl_tone");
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
      const bool ok = (progressStore.putUChar("amb_mode", static_cast<uint8_t>(scene.ambientMode())) == 1u) &&
                      (progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset())) == 1u);
      noteDirectNvsWrite(ok, "amb_mode", SetBitAmbPreset);
      if (progressStore.putUChar("juke_tr", jukeTrackIdx) == 1u) savedJukeTrackIdx = jukeTrackIdx;
      else noteDirectNvsWrite(false, "juke_tr");
    }
    jukeLoaded = false;
  }
  resumeAquariumAudioState();
  if (restoredBackup) {
    lastManualBrightAt.clear();
  }
  if (remoteCmd == "juke" && audioPackReadyFlag.load(std::memory_order_acquire)) {
    loadJukeboxTrackNow(jukeTrackIdx, true);
  } else if (remoteCmd == "sfx" && audioPackReadyFlag.load(std::memory_order_acquire)) {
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
  Serial.printf("aquarium starting on-demand Phone Wireless Studio (%s)\n", aquarium::FirmwareVersion);
  const bool bgStopped = stopAndWaitPolaroidBgLoader(2500u);
  ScopedAudioBakerPause bakerPause(4000u);
  if (!bgStopped || !bakerPause.ready) {
    Serial.printf("aquarium Phone Studio warn: bgStopped=%d bakerStopped=%d (storage ops guarded)\n",
                  bgStopped ? 1 : 0, bakerPause.ready ? 1 : 0);
  }
  waitLcdIdle();
  audio.stop();
  releaseHotSramCaches();
  guide.close();
  struct StudioScratch {
    uint16_t rawRow[aquarium::W];
    uint8_t bmpRow[aquarium::W * 3];
    uint8_t bmpHdr[aquarium::BmpHeaderSize];
    uint8_t noteBits[aquarium::Scene::BottleNoteBytes];
    uint8_t nameBits[aquarium::Scene::FishNameBytes];
    uint8_t otaHdr[aquarium::EspImageHeaderSize];
    char otaMd5[34];
    char backupBuf[8192];
    char recoveryJson[4096];
    char statusJson[2432];
    char healthJson[1792];
    char sceneryResp[160];
    char urlBuf[40];
  };
  auto *scratch = static_cast<StudioScratch *>(heap_caps_malloc(sizeof(StudioScratch), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!scratch) scratch = static_cast<StudioScratch *>(heap_caps_malloc(sizeof(StudioScratch), MALLOC_CAP_8BIT));
  if (!scratch) {
    Serial.println("aquarium Phone Studio: scratch alloc failed");
    allocHotSramCaches();
    resumeAquariumAudioState();
    return;
  }
  // v43.9 (B06): NEVER fabricate a temporary Polaroid inside the formal album when opening Phone Studio!
  // Live preview is served purely via /photo.bmp?live=1 without touching gallery count, shots, or index.
  cancelAndWaitBgNetSync(4000);

  // Connect to saved Primary (or Backup) Wi-Fi so phone stays on LAN, else fall back to zero-config AP!
  char *urlBuf = scratch->urlBuf;
  using StudioMode = aquarium::StudioNetwork;
  bool usingAp = true;
  auto tryStudioSta = [&](const char *ssid, const char *pass, uint32_t waitMs) -> bool {
    if (!ssid || !ssid[0]) return false;
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(ssid, pass);
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && !aquarium::elapsedMs(millis(), t0, waitMs)) {
      feedWdt();
      if (frame) {
        aquarium::drawPhoneStudioOverlay(frame, scene.time + aquarium::diffMs(millis(), t0) * 0.001f, nullptr, StudioMode::Connecting);
        LCD_DrawLandscape(frame);
      }
      delay(60);
    }
    return WiFi.status() == WL_CONNECTED;
  };
  if (tryStudioSta(wifiSsid, wifiPass, 4200) ||
      (wifiSsid2[0] && strcmp(wifiSsid2, wifiSsid) != 0 && tryStudioSta(wifiSsid2, wifiPass2, 3600))) {
    usingAp = false;
  } else {
    WiFi.disconnect(true, false);
  }
  bool hotspotReady = false;
  if (usingAp) {
    WiFi.mode(WIFI_AP);
    hotspotReady = WiFi.softAP(aquarium::phoneStudioSsid(), aquarium::StudioPassword);
  }
  auto refreshStudioAddress = [&]() -> StudioMode {
    const IPAddress ip = usingAp ? WiFi.softAPIP() : WiFi.localIP();
    if ((usingAp ? !hotspotReady : WiFi.status() != WL_CONNECTED) || uint32_t(ip) == 0u) {
      urlBuf[0] = 0;
      return StudioMode::Unavailable;
    }
    snprintf(urlBuf, sizeof(scratch->urlBuf), "%u.%u.%u.%u",
             unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
    return usingAp ? StudioMode::Hotspot : StudioMode::Lan;
  };
  refreshStudioAddress();

  // Heap-allocate WebServer to keep ~300 B off loopTask stack during /photo.bmp?live=1 rendering!
  WebServer *serverPtr = new (std::nothrow) WebServer(80);
  if (!serverPtr) {
    Serial.println("aquarium Phone Studio: WebServer alloc failed");
    heap_caps_free(scratch);
    if (usingAp) WiFi.softAPdisconnect(true);
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    allocHotSramCaches();
    resumeAquariumAudioState();
    return;
  }
  WebServer &server = *serverPtr;
  bool wroteNewNote = false;
  bool syncedPhoneClock = false;
  bool restoredBackup = false;
  String remoteCmd;
  int remoteId = 0;
  aquarium::ArmedDeadlineMs autoExitDeadline{};
  aquarium::ArmedDeadlineMs studioDeadline{};
  studioDeadline.setAfter(millis(), 180000UL);
  auto bumpStudioDeadline = [&]() { studioDeadline.setAfter(millis(), 180000UL); };
  server.on("/", HTTP_GET, [&]() {
    bumpStudioDeadline();
    server.sendHeader("Content-Encoding", "gzip");
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8",
                  reinterpret_cast<const char *>(aquarium::kPhoneStudioHtmlGz),
                  aquarium::kPhoneStudioHtmlGzSize);
  });
  server.on("/health", HTTP_GET, [&]() {
    bumpStudioDeadline();
    const uint32_t nowMs = millis();
    monoClock.updateMs(nowMs);
    const auto snap = buildDeviceHealthSnapshot(nowMs);
    aquarium::formatDeviceHealthJson(snap, scratch->healthJson, sizeof(scratch->healthJson));
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json; charset=utf-8", scratch->healthJson);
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
    const auto nvsSt = nvsTracker.stats();
    char *js = scratch->statusJson;
    constexpr size_t jsCap = sizeof(scratch->statusJson);
    int pos = snprintf(js, jsCap,
             "{\"fw\":\"%s\",\"cpu\":%lu,\"eco\":%d,\"bright\":%u,\"vol\":%u,\"muted\":%d,\"amb\":%u,\"hasAlarm\":%d,\"hasGreet\":%d,"
             "\"notes\":%u,\"names\":%u,\"gallery\":%u,\"alarm\":\"%02u:%02u\",\"alarmOn\":%d,"
             "\"vbat\":%.2f,\"batPct\":%d,\"usb\":%d,\"temp\":%d,\"tMin\":%d,\"tMax\":%d,\"fps\":%.1f,\"rMs\":%u,\"heap\":%lu,\"psram\":%lu,"
             "\"stMs\":%.1f,\"sbMs\":%.1f,\"fiMs\":%.1f,\"days\":%u,\"meals\":%lu,"
             "\"fsUsed\":%lu,\"fsTot\":%lu,\"fsFree\":%lu,\"stState\":\"%s\",\"stStateZh\":\"%s\","
             "\"galHealth\":\"%s\",\"galCorrupt\":%u,\"galGen\":%lu,\"wakePol\":%u,\"nvsFails\":%lu,"
             "\"hatched\":%u,\"blooms\":%u,\"bgmMask\":%u,\"favSp\":%u,\"weekFocus\":%lu,"
             "\"pm\":%u,\"cm\":%u,\"cu\":%u,\"ar\":%d,\"uh\":%u,\"inMask\":%lu,\"pinMask\":%lu,\"wifi\":\"%s\",\"wifi2\":\"%s\","
             "\"theme\":%u,\"clk\":%u,\"stars\":\"%s\",\"hats\":\"%s\","
             "\"wx\":%u,\"eggOn\":%d,\"eggSp\":%u,\"eggNest\":%u,\"eggPct\":%u,\"babies\":%u,\"fry\":%u,"
             "\"canRb\":%d,\"otaSlot\":\"%s\",\"roster\":[",
             aquarium::FirmwareVersion, static_cast<unsigned long>(currentCpuMhz), pwr.ecoMode ? 1 : 0,
             unsigned(scene.brightness()), unsigned(scene.volume()), scene.isMuted() ? 1 : 0,
             unsigned(scene.ambientMode()), audioStore.hasCustomAlarm() ? 1 : 0, audioStore.hasCustomGreet() ? 1 : 0,
             scene.customBottleNoteCount(), scene.customFishNameCount(),
             unsigned(polaroidGalleryCount.load(std::memory_order_acquire)), unsigned(scene.alarmHourValue()),
             unsigned(scene.alarmMinuteValue()), scene.isAlarmEnabled() ? 1 : 0,
             double(pwr.voltage), int(pwr.percent), pwr.usbPowered ? 1 : 0,
             int(scene.realTemperatureC()), int(scene.dailyTempMinC()), int(scene.dailyTempMaxC()), double(diagFps),
             unsigned(diagRenderMs), static_cast<unsigned long>(ESP.getFreeHeap() / 1024u),
             static_cast<unsigned long>(ESP.getFreePsram() / 1024u),
             double(diagStepTenths) * 0.1, double(diagSeabedTenths) * 0.1, double(diagFishTenths) * 0.1,
             unsigned(scene.companionDays), (unsigned long)scene.meals,
             (unsigned long)storageMgr.usedKb(), (unsigned long)storageMgr.totalKb(), (unsigned long)storageMgr.freeKb(),
             aquarium::storageStateAscii(storageMgr.currentState()),
             aquarium::storageStateZh(storageMgr.currentState()),
             aquarium::galleryHealthAscii(galleryIndex.indexHealth()),
             unsigned(galleryIndex.corruptPhotoCount()),
             (unsigned long)galleryIndex.generation(),
             unsigned(static_cast<uint8_t>(sleepCtrl.wakePolicy())),
             (unsigned long)nvsSt.saveFailCount,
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
  // v43.9.1 (B18/B19/B20): Coordinated non-destructive remount, album/audio rescan, and blank-partition init!
  server.on("/storage_retry", HTTP_POST, [&]() {
    bumpStudioDeadline();
    const auto out = performCoordinatedRemount();
    const int code = (out == aquarium::StorageInitOutcome::RemountOk) ? 200
                   : (out == aquarium::StorageInitOutcome::BusyTimeout) ? 409 : 503;
    char msg[128];
    snprintf(msg, sizeof(msg), "%s（%s）",
             aquarium::storageInitOutcomeZh(out), aquarium::storageStateZh(storageMgr.currentState()));
    server.send(code, "text/plain; charset=utf-8", msg);
  });
  server.on("/storage_check", HTTP_POST, [&]() {
    bumpStudioDeadline();
    const bool ok = performCoordinatedStorageRescan();
    const bool busy = (storageMgr.lastInitOutcome() == aquarium::StorageInitOutcome::BusyTimeout);
    const int code = ok ? 200 : (busy ? 409 : 503);
    char msg[128];
    if (busy) {
      snprintf(msg, sizeof(msg), "存储正忙，请稍后重试");
    } else {
      snprintf(msg, sizeof(msg), "存储:%s · 相册:%s(%u张)",
               aquarium::storageStateZh(storageMgr.currentState()),
               aquarium::galleryStateZh(galleryIndex.galleryState()),
               unsigned(galleryIndex.count()));
    }
    server.send(code, "text/plain; charset=utf-8", msg);
  });
  server.on("/storage_init", HTTP_POST, [&]() {
    bumpStudioDeadline();
    const String tok = server.arg("confirm");
    if (tok != aquarium::StorageFormatConfirmToken) {
      server.send(400, "text/plain; charset=utf-8", "需要明确确认口令才能初始化空白存储");
      return;
    }
    const auto out = performCoordinatedBlankInit(tok.c_str(), false);
    if (storageMgr.canAutoGenerateAssets() && !audioStore.isPackBaked()) {
      bakerPause.requestRestartOnExit();
    }
    const int code = (out == aquarium::StorageInitOutcome::InitializedFresh ||
                      out == aquarium::StorageInitOutcome::AlreadyInitializedPreserved) ? 200
                   : (out == aquarium::StorageInitOutcome::BusyTimeout) ? 409 : 500;
    server.send(code, "text/plain; charset=utf-8", aquarium::storageInitOutcomeZh(out));
  });
  // v43.9.3 (B29): Closed-loop Phone Studio orphan/candidate photo recovery endpoints!
  // Zero arbitrary paths, strict identity token verification, zero extra 153 KB permanent RAM buffer,
  // never holds polaroidMutex across slow Wi-Fi streaming, never exposes confirmed-deleted photos!
  auto parseStrictSlotArg = [](const String &s, uint8_t &outSlot) -> bool {
    if (s.length() == 0 || s.length() > 2) return false;
    unsigned v = 0u;
    for (size_t i = 0; i < s.length(); ++i) {
      const char ch = s[i];
      if (ch < '0' || ch > '9') return false;
      v = v * 10u + unsigned(ch - '0');
    }
    if (v >= aquarium::GalleryPhysicalSlots) return false;
    outSlot = uint8_t(v);
    return true;
  };
  server.on("/gallery_recovery", HTTP_GET, [&]() {
    bumpStudioDeadline();
    aquarium::StorageAccessLease lease(&storageCoord);
    if (!lease) {
      server.send(409, "text/plain; charset=utf-8", "存储正在维护，请稍后重试");
      return;
    }
    aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1500u);
    if (!lk) {
      server.send(503, "text/plain; charset=utf-8", "相册正忙，请稍后重试");
      return;
    }
    aquarium::RecoveryInventory inv{};
    aquarium::scanRecoveryCandidates(galleryIndex, galleryFs, inv, &polaroidVerifyYield);
    aquarium::formatRecoveryInventoryJson(galleryIndex, inv, scratch->recoveryJson, sizeof(scratch->recoveryJson));
    server.send(200, "application/json; charset=utf-8", scratch->recoveryJson);
  });
  auto serveRecoveryPhotoBmp = [&](bool asAttachment) {
    bumpStudioDeadline();
    uint8_t physSlot = aquarium::GallerySlotNone;
    if (!parseStrictSlotArg(server.arg("slot"), physSlot)) {
      server.send(400, "text/plain; charset=utf-8", "无效槽位编号");
      return;
    }
    const String tok = server.arg("token");
    aquarium::StorageAccessLease lease(&storageCoord);
    if (!lease) {
      server.send(409, "text/plain; charset=utf-8", "存储正在维护，请稍后重试");
      return;
    }
    uint32_t verifiedCrc = 0u;
    bool validTarget = false;
    {
      aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1500u);
      if (!lk) {
        server.send(503, "text/plain; charset=utf-8", "相册正忙，请稍后重试");
        return;
      }
      validTarget = aquarium::validateRecoveryPreviewOrExport(
          galleryIndex, galleryFs, physSlot, tok.c_str(), verifiedCrc, &polaroidVerifyYield);
    } // Release polaroidMutex BEFORE slow Wi-Fi row streaming!
    if (!validTarget) {
      server.send(404, "text/plain; charset=utf-8", "待恢复照片不存在、状态已变化或已确认删除");
      return;
    }
    char rawPath[32];
    aquarium::formatGallerySlotPath(physSlot, rawPath);
    File f = FFat.open(rawPath, FILE_READ);
    if (!f) {
      server.send(503, "text/plain; charset=utf-8", "读取待恢复照片失败");
      return;
    }
    aquarium::encodeBmpHeader24(scratch->bmpHdr, aquarium::W, aquarium::H);
    const size_t totalLen = aquarium::BmpHeaderSize + size_t(aquarium::W * 3) * size_t(aquarium::H);
    if (asAttachment) {
      char disp[64];
      snprintf(disp, sizeof(disp), "attachment; filename=\"recovery_s%u.bmp\"", unsigned(physSlot));
      server.sendHeader("Content-Disposition", disp);
    }
    server.setContentLength(totalLen);
    server.send(200, "image/bmp", "");
    WiFiClient client = server.client();
    client.write(scratch->bmpHdr, aquarium::BmpHeaderSize);
    for (int y = 0; y < aquarium::H && client.connected(); ++y) {
      const size_t rowBytes = size_t(aquarium::W) * sizeof(uint16_t);
      if (f.read(reinterpret_cast<uint8_t *>(scratch->rawRow), rowBytes) != rowBytes) break;
      aquarium::encodeRgb565RowToBgr24(scratch->rawRow, scratch->bmpRow, aquarium::W);
      client.write(scratch->bmpRow, aquarium::W * 3);
      if ((y & 15) == 15) {
        feedWdt();
        yield();
      }
    }
    f.close();
  };
  server.on("/gallery_recovery_preview", HTTP_GET, [&]() { serveRecoveryPhotoBmp(false); });
  server.on("/gallery_recovery_export",  HTTP_GET, [&]() { serveRecoveryPhotoBmp(true); });
  server.on("/gallery_recovery_restore", HTTP_POST, [&]() {
    bumpStudioDeadline();
    uint8_t physSlot = aquarium::GallerySlotNone;
    if (!parseStrictSlotArg(server.arg("slot"), physSlot)) {
      server.send(400, "text/plain; charset=utf-8", "无效槽位编号");
      return;
    }
    uint32_t expectedCrc = 0u;
    if (!aquarium::parseRecoveryToken(server.arg("token").c_str(), physSlot, expectedCrc)) {
      server.send(400, "text/plain; charset=utf-8", "照片身份校验令牌无效");
      return;
    }
    if (!storageMgr.canCommitMetadata(aquarium::GalleryMetaBytes)) {
      server.send(507, "text/plain; charset=utf-8", "存储空间不足或当前禁止写入");
      return;
    }
    aquarium::StorageAccessLease lease(&storageCoord);
    if (!lease) {
      server.send(409, "text/plain; charset=utf-8", "存储正在维护，请稍后重试");
      return;
    }
    waitLcdIdle();
    aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1500u);
    if (!lk) {
      server.send(503, "text/plain; charset=utf-8", "相册正忙，请稍后重试");
      return;
    }
    const auto cr = galleryIndex.recoverSingleOrphanPhotoTx(galleryFs, physSlot, expectedCrc, &polaroidVerifyYield);
    if (cr == aquarium::CommitResult::Success) {
      storageMgr.noteWriteSuccess(ffatBackend);
      galleryIndex.syncStoragePolicy(storageMgr);
      for (int i = 0; i < PolaroidGalleryCap; ++i) {
        if (polaroidCacheTag[i].phys != aquarium::GallerySlotNone && !isCacheTagValidForIndexLocked(i)) {
          polaroidCacheTag[i] = PolaroidCacheTag{};
        }
      }
      const uint8_t cnt = galleryIndex.count();
      polaroidGalleryCount.store(cnt, std::memory_order_release);
      if (cnt == 0u) albumIdx = 0u;
      else if (albumIdx >= cnt) albumIdx = uint8_t(cnt - 1u);
      char okMsg[128];
      snprintf(okMsg, sizeof(okMsg), "已恢复至正式相册（当前 %u/12 张，%s）",
               unsigned(cnt), aquarium::galleryStateZh(galleryIndex.galleryState()));
      server.send(200, "text/plain; charset=utf-8", okMsg);
      Serial.printf("aquarium phone recovered orphan phys=%u count=%u state=%s\n",
                    unsigned(physSlot), unsigned(cnt), aquarium::galleryStateAscii(galleryIndex.galleryState()));
    } else if (cr == aquarium::CommitResult::Indeterminate) {
      resetPolaroidCacheLocked();
      storageMgr.enterRecoveryRequired("GALLERY_REC_INDET");
      server.send(202, "text/plain; charset=utf-8", "恢复结果待确认，请稍后重新检查相册");
    } else {
      const auto fr = galleryIndex.lastFailReason();
      const int code = (fr == aquarium::GalleryFailReason::AlbumFull ||
                        fr == aquarium::GalleryFailReason::AlreadyRestored ||
                        fr == aquarium::GalleryFailReason::TokenMismatch ||
                        fr == aquarium::GalleryFailReason::DeletedPhoto) ? 409
                     : (fr == aquarium::GalleryFailReason::LowSpace) ? 507 : 400;
      server.send(code, "text/plain; charset=utf-8", aquarium::galleryFailReasonZh(fr));
    }
  });
  server.on("/gallery_recovery_free_slot", HTTP_POST, [&]() {
    bumpStudioDeadline();
    const String idxStr = server.arg("logical");
    if (idxStr.length() == 0 || idxStr.length() > 2) {
      server.send(400, "text/plain; charset=utf-8", "无效相册位置");
      return;
    }
    const int idx = idxStr.toInt();
    if (idx < 0 || idx >= aquarium::GalleryLogicalCap) {
      server.send(400, "text/plain; charset=utf-8", "相册位置越界");
      return;
    }
    if (!galleryIndex.canFreeSlotForRecovery()) {
      server.send(409, "text/plain; charset=utf-8", "当前状态不允许腾出相册空位");
      return;
    }
    const auto cr = deletePolaroidSlot(uint8_t(idx));
    if (cr == aquarium::CommitResult::Success) {
      server.send(200, "text/plain; charset=utf-8", "已删除所选照片腾出 1 个空位，请点击「恢复至相册」");
    } else if (cr == aquarium::CommitResult::Indeterminate) {
      server.send(202, "text/plain; charset=utf-8", "删除结果待确认，请稍后重新检查相册");
    } else {
      server.send(400, "text/plain; charset=utf-8", aquarium::galleryFailReasonZh(galleryIndex.lastFailReason()));
    }
  });
  // v43.9.1 (B02+B11+B18+B30): Crash-recoverable transactional streaming audio upload with live B30 diagnostics!
  aquarium::AudioUploadSession auSession;
  server.on("/audio_upload", HTTP_POST,
    [&]() {
      const auto targetSlot = auSession.currentSlot();
      const auto cr = auSession.commitEx();
      audioUploadActive.store(false, std::memory_order_release);
      if (cr == aquarium::CommitResult::Success) {
        audio.stopJukeboxClip();
        audio.stopSfxClip();
        audioStore.refreshFlags();
        storageMgr.noteWriteSuccess(ffatBackend);
        audioDiag.refreshSlot(audioFs, targetSlot, false); // B30: Live per-slot refresh!
        jukeLoaded = false; // Reload fresh track when returning to tank!
        jukeAlarmLoaded = false;
        server.send(200, "text/plain; charset=utf-8", "OK");
        Serial.printf("aquarium phone uploaded custom audio slot=%u (%u B)\n",
                      unsigned(static_cast<uint8_t>(targetSlot)), unsigned(auSession.bytesWritten()));
      } else if (cr == aquarium::CommitResult::Indeterminate) {
        storageMgr.enterRecoveryRequired("AUDIO_INDET");
        audioStore.refreshFlags();
        audioDiag.noteUploadFailure();
        audioDiag.refreshSlot(audioFs, targetSlot, false); // B30: Live per-slot refresh!
        server.send(202, "text/plain; charset=utf-8", aquarium::audioUploadErrorZh(aquarium::AudioUploadError::CommitIndeterminate));
        Serial.printf("aquarium phone audio upload INDETERMINATE slot=%u\n",
                      unsigned(static_cast<uint8_t>(targetSlot)));
      } else {
        storageMgr.refreshSpace(ffatBackend);
        audioDiag.noteUploadFailure();
        if (targetSlot != aquarium::AudioSlotId::Invalid) {
          audioDiag.refreshSlot(audioFs, targetSlot, false); // B30: Live per-slot refresh!
        }
        const auto err = auSession.error();
        const int code = (err == aquarium::AudioUploadError::LowSpace) ? 507
                       : (err == aquarium::AudioUploadError::StorageNotReady ||
                          err == aquarium::AudioUploadError::BakerBusy ||
                          err == aquarium::AudioUploadError::RecoveryPending) ? 503
                       : 400;
        server.send(code, "text/plain; charset=utf-8", aquarium::audioUploadErrorZh(err));
        Serial.printf("aquarium phone audio upload failed err=%s (%s)\n",
                      aquarium::audioUploadErrorCode(err), aquarium::audioUploadErrorZh(err));
      }
    },
    [&]() {
      HTTPUpload &up = server.upload();
      if (up.status == UPLOAD_FILE_START) {
        bumpStudioDeadline();
        const String slot = server.arg("slot");
        const String szArg = server.arg("size");
        const size_t sizeHint = szArg.length() > 0 ? static_cast<size_t>(std::max(0LL, atoll(szArg.c_str()))) : 0u;
        if (storageCoord.isMaintenanceRequestedOrActive()) {
          auSession.abort(aquarium::AudioUploadError::BakerBusy);
          return;
        }
        audioUploadActive.store(true, std::memory_order_release);
        if (!auSession.begin(audioFs, storageMgr.currentState(),
                             audioBakerRunning.load(std::memory_order_acquire),
                             slot.c_str(), sizeHint)) {
          audioUploadActive.store(false, std::memory_order_release);
          const auto parsedSlot = aquarium::parseAudioSlotName(slot.c_str());
          if (parsedSlot != aquarium::AudioSlotId::Invalid) {
            audioDiag.refreshSlot(audioFs, parsedSlot, false);
          }
        } else {
          audioDiag.refreshSlot(audioFs, auSession.currentSlot(), true); // B30: Mark Uploading
        }
      } else if (up.status == UPLOAD_FILE_WRITE) {
        feedWdt();
        if (!auSession.writeChunk(up.buf, up.currentSize)) {
          audioUploadActive.store(false, std::memory_order_release);
        }
      } else if (up.status == UPLOAD_FILE_ABORTED) {
        const auto abSlot = auSession.currentSlot();
        auSession.abort(aquarium::AudioUploadError::Aborted);
        audioUploadActive.store(false, std::memory_order_release);
        audioDiag.noteUploadFailure();
        if (abSlot != aquarium::AudioSlotId::Invalid) {
          audioDiag.refreshSlot(audioFs, abSlot, false); // B30: Clear Uploading & inspect real state!
        }
      }
    });
  server.on("/audio_clear", HTTP_POST, [&]() {
    bumpStudioDeadline();
    // B16: Allowed in BOTH Ready and LowSpace so users can delete music to free space!
    if (!storageMgr.canDelete()) {
      server.send(503, "text/plain; charset=utf-8", aquarium::storageStateZh(storageMgr.currentState()));
      return;
    }
    if (audioBakerRunning.load(std::memory_order_acquire)) {
      server.send(503, "text/plain; charset=utf-8", "设备正在准备音频");
      return;
    }
    const String slotStr = server.arg("slot");
    const auto slotId = aquarium::parseAudioSlotName(slotStr.c_str());
    if (slotId == aquarium::AudioSlotId::Invalid) {
      server.send(400, "text/plain; charset=utf-8", "未知音频槽位");
      return;
    }
    aquarium::StorageAccessLease lease(&storageCoord);
    if (!lease) {
      server.send(409, "text/plain; charset=utf-8", "存储正在维护，请稍后重试");
      return;
    }
    audio.stopJukeboxClip();
    audio.stopSfxClip();
    const auto cr = aquarium::deleteCustomAudioSlot(audioFs, slotId, storageMgr);
    audioStore.refreshFlags();
    storageMgr.refreshSpace(ffatBackend);
    audioDiag.refreshSlot(audioFs, slotId, false); // B30: Live per-slot refresh (Empty / CleanupPending / DeletePending)!
    if (polaroidMutex.valid()) {
      aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 500u);
      if (lk) galleryIndex.syncStoragePolicy(storageMgr); // B24: Restore photo-save permission if audio delete cleared LowSpace!
    }
    if (cr == aquarium::CommitResult::Success) {
      // Section 8.5: Reset jukeTrackIdx ONLY when deletion is confirmed!
      if ((slotId == aquarium::AudioSlotId::Bgm1 && jukeTrackIdx == 3u) ||
          (slotId == aquarium::AudioSlotId::Bgm2 && jukeTrackIdx == 4u) ||
          (slotId == aquarium::AudioSlotId::Bgm3 && jukeTrackIdx == 5u)) {
        jukeTrackIdx = 0u;
        if (progressReady && progressStore.putUChar("juke_tr", 0u) == 1u) savedJukeTrackIdx = 0u;
      }
      jukeLoaded = false;
      jukeAlarmLoaded = false;
      server.send(200, "text/plain; charset=utf-8", "CLEARED");
    } else if (cr == aquarium::CommitResult::Indeterminate) {
      audioDiag.noteDeleteFailure();
      storageMgr.enterRecoveryRequired("AUDIO_DEL_INDET");
      server.send(202, "text/plain; charset=utf-8", "删除结果待确认，请稍后重新检查存储");
    } else {
      audioDiag.noteDeleteFailure();
      server.send(500, "text/plain; charset=utf-8", "删除失败");
    }
  });
  // v43.4 Phone Studio 6.7 Streaming A/B Wireless OTA (zero big RAM buffers, header-validated before flash erase!)
  bool otaOk = false;
  bool otaStarted = false;
  bool otaFinalOk = false;
  size_t otaExpectedSize = 0;
  size_t otaBytes = 0;
  size_t otaHdrLen = 0;
  float otaLastFrac = 0.0f;
  aquarium::ArmedTimestampMs otaLastLcdAt{};
  int otaLastLcdPct = -1;
  const char *otaErr = "BAD_HEADER";
  aquarium::ArmedDeadlineMs otaHoldOverlayDeadline{};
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
          otaHoldOverlayDeadline.setAfter(millis(), 2800UL);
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
        bumpStudioDeadline();
        otaOk = false;
        otaStarted = false;
        otaFinalOk = false;
        otaExpectedSize = 0;
        otaBytes = 0;
        otaHdrLen = 0;
        otaLastFrac = 0.0f;
        otaLastLcdAt.clear();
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
        const bool otaBgOk = stopAndWaitPolaroidBgLoader(2500u);
        const bool otaBakeOk = bakerPause.pauseNow(4000u);
        if (!otaBgOk || !otaBakeOk) {
          otaErr = "STORAGE_BUSY";
          Serial.printf("aquarium OTA rejected: storage task busy bg=%d bake=%d\n", otaBgOk ? 1 : 0, otaBakeOk ? 1 : 0);
          return;
        }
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
        if (frame && (!otaLastLcdAt.isArmed() || otaLastLcdAt.hasElapsed(nowMs, 120UL) ||
                      (pctNow - otaLastLcdPct >= 3 && otaLastLcdAt.hasElapsed(nowMs, 60UL)))) {
          otaLastLcdAt.arm(nowMs);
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
          (void)park.refundTankTreat();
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
          otaHoldOverlayDeadline.setAfter(millis(), 2800UL);
        }
      }
    });
  server.on("/ota_rollback", HTTP_POST, [&]() {
    bumpStudioDeadline();
    if (Update.canRollBack()) {
      const bool rbBgOk = stopAndWaitPolaroidBgLoader(2500u);
      const bool rbBakeOk = bakerPause.pauseNow(4000u);
      if (!rbBgOk || !rbBakeOk) {
        Serial.printf("aquarium OTA rollback rejected: storage task busy bg=%d bake=%d\n",
                      rbBgOk ? 1 : 0, rbBakeOk ? 1 : 0);
        server.send(503, "text/plain", "STORAGE_BUSY");
        return;
      }
      (void)park.refundTankTreat();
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
      lastManualBrightAt.arm(millis());
      smoothBrightness = float(scene.brightness());
      appliedBrightness = scene.brightness();
      appliedDuty10 = aquarium::perceptualBacklightDuty10Bit(smoothBrightness);
      Set_Backlight_Fine(smoothBrightness);
      if (progressReady) {
        const bool ok = (progressStore.putUChar("day_bright", scene.dayBrightnessValue()) == 1u) &&
                        (progressStore.putUChar("night_bright", scene.nightBrightnessValue()) == 1u);
        noteDirectNvsWrite(ok, "bright", SetBitBright);
      }
    }
    if (server.hasArg("muted")) {
      scene.setMuted(server.arg("muted").toInt() != 0);
      if (progressReady) noteDirectNvsWrite(progressStore.putBool("muted", scene.isManualMuted()) == 1u, "muted", SetBitVolMute);
    }
    if (server.hasArg("vol")) {
      const int v = std::max(0, std::min(100, int(server.arg("vol").toInt())));
      scene.setVolume(uint8_t(v));
      if (progressReady) {
        const bool ok = (progressStore.putBool("muted", scene.isManualMuted()) == 1u) &&
                        (progressStore.putUChar("volume", scene.storedVolume()) == 1u);
        noteDirectNvsWrite(ok, "vol_mute", SetBitVolMute);
      }
    }
    if (server.hasArg("amb")) {
      const int a = server.arg("amb").toInt();
      if (a >= 0 && a <= 5) {
        scene.setAmbientMode(static_cast<aquarium::AmbientMode>(a));
        if (progressReady) {
          const bool ok = (progressStore.putUChar("amb_mode", uint8_t(a)) == 1u) &&
                          (progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset())) == 1u);
          noteDirectNvsWrite(ok, "amb_preset", SetBitAmbPreset);
        }
      }
    }
    if (server.hasArg("wx")) {
      const int w = server.arg("wx").toInt();
      if (w >= 0 && w < int(aquarium::WeatherOverrideCount)) {
        scene.setWeatherOverride(static_cast<aquarium::WeatherOverride>(w), false);
        if (progressReady) {
          if (progressStore.putUChar("wx_mode", uint8_t(w)) != 1u) {
            nvsTracker.noteFlushOutcome(false, millis(), monoClock.uptimeSec(millis()), "wx_mode");
          }
        }
      }
    }
    if (server.hasArg("wake")) {
      const int wk = server.arg("wake").toInt();
      if (wk >= 0 && wk <= 2) {
        sleepCtrl.setWakePolicy(aquarium::sanitizeWakePolicy(uint8_t(wk)));
        if (progressReady) {
          if (progressStore.putUChar("wake_pol", uint8_t(wk)) != 1u) {
            nvsTracker.noteFlushOutcome(false, millis(), monoClock.uptimeSec(millis()), "wake_pol");
          }
        }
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
      const bool ok = writeRtcDateTime(uint16_t(yy), uint8_t(mo), uint8_t(dd), uint8_t(hh), uint8_t(mi), uint8_t(ss));
      lastClockMs = millis();
      clockSync.onExplicitDateTimeSync(aquarium::park::TimeSource::PhoneAutoSync,
                                       uint16_t(yy), uint8_t(mo), uint8_t(dd),
                                       uint8_t(hh), uint8_t(mi), uint8_t(ss), lastClockMs, ok);
      savedLastClockMin = rtcMinutes;
      bootSyncSucceededTime = true;
      park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
      if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
      scene.applyCalendarDate(rtcDate);
      audio.setAirStoneLevel(scene.propEnabled(aquarium::Scene::PropAirStone) ? scene.airStoneLevel() : 0);
      scene.applyClockMinutes(rtcMinutes, wasUncal);
      audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
      audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
      syncedPhoneClock = true;
      server.send(200, "text/plain", "SYNCED");
      Serial.printf("aquarium phone synced clock %04d-%02d-%02d %02d:%02d:%02d rtc_ok=%d\n", yy, mo, dd, hh, mi, ss, ok);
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
        const bool ok = (progressStore.putBool("alarm_on", scene.isAlarmEnabled()) == 1u) &&
                        (progressStore.putUShort("alarm_hm", static_cast<uint16_t>(scene.alarmMinutesOfDay())) == sizeof(uint16_t));
        noteDirectNvsWrite(ok, "alarm", SetBitAlarm);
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
        autoExitDeadline.setAfter(millis(), 260u);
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
          const bool ok = (progressStore.putUChar("theme", uint8_t(val)) == 1u) &&
                          (progressStore.putUChar("eco_preset", static_cast<uint8_t>(scene.currentEcoPreset())) == 1u);
          noteDirectNvsWrite(ok, "theme", SetBitTheme | SetBitAmbPreset);
        }
        server.send(200, "text/plain", "THEME_OK");
        Serial.printf("aquarium phone remote theme=%d\n", val);
      } else if (act == "clock" && val >= 0 && val < 4) {
        scene.setBigClockStyle(static_cast<aquarium::BigClockStyle>(val));
        if (progressReady) noteDirectNvsWrite(progressStore.putUChar("clock_sty", uint8_t(val)) == 1u, "clock_sty", SetBitClockSty);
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
      if (ex != 0) autoExitDeadline.setAfter(millis(), 420u);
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
      park.sync(scene);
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
      const bool ok = (progressStore.putString("wifi_ssid", wifiSsid) == strlen(wifiSsid)) &&
                      (progressStore.putString("wifi_pass", wifiPass) == strlen(wifiPass)) &&
                      (progressStore.putString("wifi_ssid2", wifiSsid2) == strlen(wifiSsid2)) &&
                      (progressStore.putString("wifi_pass2", wifiPass2) == strlen(wifiPass2));
      noteDirectNvsWrite(ok, "wifi_creds");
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
    // v43.9 (B06): Strict separation between Live Preview (?live=1) and Formal Polaroid Album (?slot=N).
    if (server.hasArg("live") && presentFrame) {
      waitLcdIdle();
      scene.draw(presentFrame, false, true);
      src = presentFrame;
    } else {
      const int wantSlot = server.hasArg("slot") ? server.arg("slot").toInt() : 0;
      src = getPolaroidSlot(wantSlot);
      if (!src) {
        server.send(404, "text/plain; charset=utf-8", "NO_PHOTO");
        return;
      }
    }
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
      if ((y & 15) == 15) { feedWdt(); yield(); }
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
  Serial.printf("aquarium Phone Studio 7.2 live at http://%s (ap=%d gallery=%u storage=%s)\n",
                urlBuf, usingAp, unsigned(polaroidGalleryCount.load(std::memory_order_acquire)),
                aquarium::storageStateAscii(storageMgr.currentState()));

  const uint32_t startMs = millis();
  studioDeadline.setAfter(startMs, 180000UL);
  aquarium::ArmedTimestampMs lastDrawAt{};
  float anim = scene.time;
  bool studioShutdownReq = false;
  while (studioDeadline.isActive(millis())) {
    feedWdt();
    server.handleClient();
    const uint32_t now = millis();
    monoClock.updateMs(now);
    if (autoExitDeadline.isExpired(now)) break;
    const bool holdOta = otaHoldOverlayDeadline.isActive(now);
    if (frame && !holdOta && (!lastDrawAt.isArmed() || lastDrawAt.hasElapsed(now, 85u))) {
      lastDrawAt.arm(now);
      anim += 0.085f;
      const auto mode = refreshStudioAddress();
      aquarium::drawPhoneStudioOverlay(frame, anim, urlBuf, mode);
      const float hold = power.status().shutdownHold;
      if (hold > 0.01f) aquarium::drawPowerHoldOverlay(frame, hold);
      LCD_DrawLandscape(frame);
    }
    if (touchReady && aquarium::elapsedMs(now, startMs, 800u) && Touch2_Read_Data()) {
      uint16_t rx = 0, ry = 0;
      uint8_t pts = 0;
      if (Touch2_Get_XY(&rx, &ry, nullptr, &pts, 1) && pts > 0) break;
    }
    const auto pev = power.update(now);
    if (pev == aquarium::PowerEvent::RequestShutdown) {
      studioShutdownReq = true;
      break;
    }
    if (pev == aquarium::PowerEvent::ToggleScreen) break;
    delay(8);
  }
  const auto abSlot = auSession.currentSlot();
  const bool wasAudioUploading = audioUploadActive.exchange(false, std::memory_order_acq_rel);
  auSession.abort();
  if (wasAudioUploading && abSlot != aquarium::AudioSlotId::Invalid) {
    audioDiag.noteUploadFailure();
    audioDiag.refreshSlot(audioFs, abSlot, false);
  }
  if (Update.isRunning()) Update.abort();
  server.stop();
  delete serverPtr;
  heap_caps_free(scratch);
  if (usingAp) WiFi.softAPdisconnect(true);
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF); // Back to strict 0 Wi-Fi standby power!
  if (studioShutdownReq) {
    Serial.println("aquarium Phone Studio closed -> long-press shutdown");
    executeSafeShutdown("long_press_studio");
    lastFrameUs = micros();
    return;
  }
  allocHotSramCaches();
  applyPhoneStudioRemoteCmd(remoteCmd, remoteId, wroteNewNote, restoredBackup, syncedPhoneClock);
  Serial.println("aquarium Phone Studio closed (WiFi OFF)");
  motion.resetForWake(false);
  smoothTiltX = smoothTiltY = 0.0f;
  scene.resetWaterMotion();
  lastActivityMs = millis();
  lastFrameUs = micros();
}

static bool probeRtcOnWire() {
  constexpr uint8_t RtcAddr = 0x51;
  Wire.beginTransmission(RtcAddr);
  return Wire.endTransmission() == 0;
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
  park.pause();
  flushPark(true);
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
    progressStore.remove("growth_v1");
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
  motion.clearGyroSlosh();
  smoothTiltX = smoothTiltY = 0.0f;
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
  scene.growthDirty = false;
  scene.nightlightToneDirty = false;
  scene.focusWeekDirty = false;
  park.sync(scene); // Soft tank reset preserves independently earned park rewards.
  prevUnlockedHidden = scene.unlockedHidden;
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
    // Serial RTC sync: supports "THH:MM[:SS]" OR "TYYYY-MM-DD HH:MM[:SS]" (or "C...")!
    char buf[32]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && millis() - start < 150) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    aquarium::SerialClockCommand cmd{};
    if (aquarium::parseSerialClockCommand(buf, cmd)) {
      const bool wasUncal = (rtcMinutes < 0);
      if (cmd.hasDate) {
        const bool ok = writeRtcDateTime(cmd.year, cmd.month, cmd.day, cmd.hour, cmd.minute, cmd.second);
        lastClockMs = millis();
        clockSync.onExplicitDateTimeSync(aquarium::park::TimeSource::ManualUser,
                                         cmd.year, cmd.month, cmd.day,
                                         cmd.hour, cmd.minute, cmd.second, lastClockMs, ok);
        savedLastClockMin = rtcMinutes;
        park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
        if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
        scene.applyCalendarDate(rtcDate);
        syncAirStoneAudioLevel();
        scene.applyClockMinutes(rtcMinutes, wasUncal);
        audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
        audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
        Serial.printf("rtc date synced %04u-%02u-%02u %02u:%02u:%02u ok=%d days=%u quiet=%d\n",
                      unsigned(cmd.year), unsigned(cmd.month), unsigned(cmd.day),
                      unsigned(cmd.hour), unsigned(cmd.minute), unsigned(cmd.second),
                      ok, unsigned(scene.companionDays), scene.isQuiet());
      } else {
        const bool ok = writeRtcDateTime(rtcDate.year, rtcDate.month, rtcDate.day, cmd.hour, cmd.minute, cmd.second);
        lastClockMs = millis();
        clockSync.onManualTimeOnly(cmd.hour, cmd.minute, cmd.second, lastClockMs, ok);
        savedLastClockMin = rtcMinutes;
        park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
        if (progressReady) progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes));
        scene.applyClockMinutes(rtcMinutes, wasUncal);
        audio.setNightAmbience(scene.isQuiet() || scene.isLateNightAwake());
        audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
        Serial.printf("rtc synced %02u:%02u:%02u ok=%d quiet=%d\n",
                      unsigned(cmd.hour), unsigned(cmd.minute), unsigned(cmd.second),
                      ok, scene.isQuiet());
      }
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
        const bool ok = (progressStore.putChar("temp_c", static_cast<int8_t>(tc)) == 1u) &&
                        (progressStore.putUChar("weather_k", static_cast<uint8_t>(wk)) == 1u);
        noteDirectNvsWrite(ok, "weather");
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
      if (audioBakerRunning.load(std::memory_order_acquire)) {
        audioBakerStopReq.store(true, std::memory_order_release);
        (void)aquarium::waitForAtomicFlagClear(audioBakerRunning, 180u,
                                               []() { return millis(); }, []() { feedWdt(); delay(10); });
      }
      park.pause();
      (void)park.refundTankTreat();
      flushPark(true);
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
  if (command == 'H' || command == 'h') {
    // v43.9.1 Lightweight Device Health Diagnostics JSON (guaranteed zero Wi-Fi passwords!)
    const uint32_t nowMs = millis();
    monoClock.updateMs(nowMs);
    constexpr size_t HealthJsonCap = 1792u;
    char *hbuf = static_cast<char *>(heap_caps_malloc(HealthJsonCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!hbuf) hbuf = static_cast<char *>(malloc(HealthJsonCap));
    if (hbuf) {
      const auto snap = buildDeviceHealthSnapshot(nowMs);
      aquarium::formatDeviceHealthJson(snap, hbuf, HealthJsonCap);
      Serial.printf("aquarium health %s\n", hbuf);
      heap_caps_free(hbuf);
    }
    return;
  }
  if (command == 'K' || command == 'k') {
    // v43.9 (B05): Wake Policy setter ("K0"=Sensitive, "K1"=Balanced, "K2"=UltraEco)
    char buf[4]{};
    size_t n = 0;
    const uint32_t start = millis();
    while (n < sizeof(buf) - 1 && !aquarium::elapsedMs(millis(), start, 80u)) {
      if (Serial.available()) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') break;
        buf[n++] = ch;
      }
    }
    const int wp = atoi(buf);
    if (wp >= 0 && wp <= 2) {
      const auto pol = aquarium::sanitizeWakePolicy(uint8_t(wp));
      sleepCtrl.setWakePolicy(pol);
      markSettingsNvsDirty(SetBitWakePol, millis());
      Serial.printf("aquarium wake_policy=%u(%s) flip_worst_ms=%u\n",
                    unsigned(wp), aquarium::wakePolicyAscii(pol),
                    unsigned(aquarium::wakePolicyWorstCaseFlipLatencyMs(pol)));
    }
    return;
  }
  if (command == 'Q' || command == 'q') {
    // v24.0/v43.9 Instant PC Companion Hardware & Ecosystem Telemetry Query ("Q")
    const auto pwr = power.status();
    Serial.printf(
        "aquarium status {\"fw\":\"%s\",\"fps\":%.1f,\"cpu\":%lu,\"vbat\":%.2f,\"pct\":%d,\"usb\":%d,\"eco\":%d,"
        "\"bright\":%u,\"vol\":%u,\"muted\":%d,\"amb\":%u,\"temp\":%d,\"days\":%u,\"meals\":%lu,\"fish\":%u,"
        "\"heap\":%u,\"psram\":%u,\"fs\":\"%s\",\"wake\":\"%s\",\"imu\":\"%s\",\"nvs_err\":%lu}\n",
        aquarium::FirmwareVersion, double(diagFps), static_cast<unsigned long>(currentCpuMhz), double(pwr.voltage), int(pwr.percent),
        pwr.usbPowered ? 1 : 0, pwr.ecoMode ? 1 : 0, unsigned(scene.brightness()), unsigned(scene.volume()),
        scene.isMuted() ? 1 : 0, unsigned(scene.ambientMode()), int(scene.realTemperatureC()),
        unsigned(scene.companionDays), static_cast<unsigned long>(scene.meals), unsigned(scene.fishCount()),
        unsigned(ESP.getFreeHeap()), unsigned(ESP.getFreePsram()),
        aquarium::storageStateAscii(storageMgr.currentState()),
        aquarium::wakePolicyAscii(sleepCtrl.wakePolicy()),
        aquarium::imuStateAscii(imuRecovery.state()),
        (unsigned long)nvsTracker.stats().saveFailCount);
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
        const bool ok = (progressStore.putString("wifi_ssid", wifiSsid) == strlen(wifiSsid)) &&
                        (progressStore.putString("wifi_pass", wifiPass) == strlen(wifiPass)) &&
                        (progressStore.putString("wifi_ssid2", wifiSsid2) == strlen(wifiSsid2)) &&
                        (progressStore.putString("wifi_pass2", wifiPass2) == strlen(wifiPass2));
        noteDirectNvsWrite(ok, "wifi_creds");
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
        const bool ok = (progressStore.putBool("muted", scene.isManualMuted()) == 1u) &&
                        (progressStore.putUChar("volume", scene.storedVolume()) == 1u);
        noteDirectNvsWrite(ok, "vol_mute", SetBitVolMute);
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
  if (command == 'Z') {
    if (!imuRecovery.canSample()) {
      Serial.printf("imu recalibration failed: sensor unavailable (state=%s)\n",
                    aquarium::imuStateAscii(imuRecovery.state()));
      return;
    }
    const auto prevGyroState = motion.gyroBiasConfidence();
    motion.recenter();
    park.onAxisMappingChanged();
    smoothTiltX = smoothTiltY = 0.0f;
    scene.resetWaterMotion();
    Serial.printf("imu recalibration ok: neutral & gyro bias cleared (prev_gyro=%s; hold still ~1s)\n",
                  aquarium::MotionInput::gyroBiasStateAscii(prevGyroState));
    return;
  }
  if (command != 'R' && command != 'D') return;
  if (!imuRecovery.isReady()) {
    Serial.printf("imu calibration unavailable: sensor state=%s\n",
                  aquarium::imuStateAscii(imuRecovery.state()));
    return;
  }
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
  park.onAxisMappingChanged();
  pendingRight = 0;
  const bool saved = progressReady
      && progressStore.putBytes("imu_axes", &screenAxes, sizeof(screenAxes)) == sizeof(screenAxes);
  Serial.printf("imu calibration applied right=%d down=%d saved=%d; return to rest and send Z\n",
                screenAxes.right, screenAxes.down, saved);
}

static void updateDaylight(bool initialSync) {
  const uint32_t clockNowMs = millis();
  // B21: If a prior explicit sync (NTP/Phone/Manual) succeeded in RAM while hardware RTC I2C write
  // failed, attempt one clean deferred write-back before polling so hardware RTC catches up.
  if (clockSync.needsHwRtcSync()) {
    uint16_t yy = 0;
    uint8_t mo = 0, dd = 0, hh = 0, mm = 0, ss = 0;
    if (clockSync.currentCivilForHwWrite(clockNowMs, yy, mo, dd, hh, mm, ss) &&
        writeRtcDateTime(yy, mo, dd, hh, mm, ss)) {
      clockSync.markHwRtcSynced();
    }
  }
  uint8_t control = 0;
  uint8_t dt[7]{};
  bool readOk = false;
  for (int attempt = 0; attempt < 2 && !readOk; ++attempt) {
    if (attempt > 0) delay(2);
    readOk = rtcRead(0, &control, 1) && rtcRead(4, dt, sizeof(dt));
  }
  const auto pollRes = clockSync.onRtcPoll(readOk, control, dt, clockNowMs);
  if (pollRes.rtcJumpDowngraded) {
    Serial.printf("aquarium rtc jump detected -> downgrade parkTimeSource\n");
  }
  park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
  scene.applyCalendarDate(rtcDate);
  syncAirStoneAudioLevel();
  scene.applyClockMinutes(rtcMinutes, initialSync);
  audio.setLateNightSoft(aquarium::isLateNightEarCareHour(rtcMinutes));
  if (initialSync) scene.triggerDailyGreeting();
  lastClockMs = millis();
}

// v43.9 (B09): Unified checked full-state NVS flush (zero duplicate write logic, honest outcome logging,
// bounded time budget on critical low-battery shutdown so power-off never hangs if NVS fails!).
static bool flushAllStateNow(bool criticalBattery) {
  if (!progressReady) {
    Serial.println("aquarium state save skipped: NVS unavailable");
    return false;
  }
  const uint32_t nowMs = millis();
  monoClock.updateMs(nowMs);
  recordedMeals = scene.meals;
  progressDirty = true;
  scene.collectionDirty = true;
  scene.wonderDirty = true;
  scene.statsDirty = true;
  scene.layoutDirty = true;
  scene.pinnedDirty = true;
  scene.dailyGoalsDirty = true;
  scene.hatsDirty = true;
  scene.badgesDirty = true;
  scene.ecoDirty = true;
  scene.growthDirty = true;
  scene.nightlightToneDirty = true;
  scene.focusWeekDirty = true;
  scene.sceneryDirty = true;
  scene.bottleNotesDirty = true;
  scene.nicknamesDirty = true;
  if (scene.lastFedDate() >= 20240101u) scene.lastFedDirty = true;
  if (scene.lastPearlDate() >= 20240101u) scene.lastPearlDirty = true;
  if (scene.digestDate() >= 20240101u && scene.digestMinutes() >= 0) scene.digestStampDirty = true;
  guidePageDirty = true;
  markSettingsNvsDirty(SetBitAllMask, nowMs);

  const bool parkOk = flushPark(true, nowMs, criticalBattery);
  const bool progOk = saveProgressIfDue(nowMs, true, criticalBattery);
  const bool setOk = aquarium::NvsPersistenceTracker::withinShutdownBudget(nowMs, millis(), criticalBattery)
                     ? flushSettingsNvsIfDue(millis(), true) : false;
  bool auxOk = true;
  if (aquarium::NvsPersistenceTracker::withinShutdownBudget(nowMs, millis(), criticalBattery)) {
    if (progressStore.putUChar("juke_tr", jukeTrackIdx) == 1u) savedJukeTrackIdx = jukeTrackIdx;
    else auxOk = false;
    if (rtcMinutes >= 0 && progressStore.putShort("last_min", static_cast<int16_t>(rtcMinutes)) != sizeof(int16_t)) {
      auxOk = false;
    }
  }
  const bool allOk = parkOk && progOk && setOk && auxOk;
  Serial.printf("aquarium state & settings flush ok=%d park=%d prog=%d set=%d fails=%lu pending=0x%lx\n",
                allOk ? 1 : 0, parkOk ? 1 : 0, progOk ? 1 : 0, setOk ? 1 : 0,
                (unsigned long)nvsTracker.stats().saveFailCount,
                (unsigned long)nvsTracker.pendingSettingsMask());
  return allOk;
}

__attribute__((noinline))
static void executeSafeShutdown(const char *reason, bool silent) {
  park.pause();
  // Refund an unconsumed 5-pearl Rainbow Fairy Treat bought in Park Shop if powering off before returning to tank!
  (void)park.refundTankTreat();
  const bool isCritBat = reason && (strstr(reason, "critical") != nullptr);
  Serial.printf("aquarium safe shutdown triggered reason=%s silent=%d crit=%d\n", reason, silent ? 1 : 0, isCritBat ? 1 : 0);
  bootFadeActive = false;
  feedWdt();
  // B18: Best-effort bounded stop of background storage tasks (critical low-battery NEVER blocks shutdown!).
  audioBakerStopReq.store(true, std::memory_order_release);
  const bool bgDone = stopAndWaitPolaroidBgLoader(isCritBat ? 350u : 1500u);
  const bool bakeDone = aquarium::waitForAtomicFlagClear(audioBakerRunning, isCritBat ? 250u : 1500u,
                                                         []() { return millis(); }, []() { feedWdt(); delay(12); });
  if (!bgDone || !bakeDone) {
    Serial.printf("aquarium shutdown proceeding with bounded wait (bg=%d bake=%d crit=%d)\n",
                  bgDone ? 1 : 0, bakeDone ? 1 : 0, isCritBat ? 1 : 0);
  }
  if (bgNetSyncRunning.load(std::memory_order_acquire)) cancelAndWaitBgNetSync(isCritBat ? 500u : 1500u);
  feedWdt();
  waitLcdIdle();
  // 1. Immediately persist aquarium state & system settings within bounded budget.
  flushAllStateNow(isCritBat);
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
  cancelAndWaitBgNetSync(isCritBat ? 400u : 1500u);
  feedWdt();
  LCD_Sleep(true);
  // 4. Release BAT_Control (GPIO7=LOW). Cuts power on pure battery; enters UsbStandby on USB!
  Serial.println("aquarium releasing BAT_Control=LOW (pure battery cuts power; USB enters standby)");
  Serial.flush();
  sleepCtrl.enterScreenOff(isCritBat ? aquarium::ScreenOffReason::LowBattery : aquarium::ScreenOffReason::Shutdown, millis());
  power.releasePowerHold(&feedWdt);
  Serial.println("aquarium still powered -> USB standby (press Key_BAT to wake)");
}

void setup() {
  // v43.6 Always clear RTC force-download bit on normal firmware boot (belt-and-suspenders safety!)
  REG_CLR_BIT(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
  const uint32_t bootT0 = millis();
  monoClock.reset(bootT0);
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
  loadParkFromNvs(true);
  prevUnlockedHidden = scene.unlockedHidden;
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
    polaroidCacheTag[gi] = PolaroidCacheTag{};
  }
  // B17: Bind storage write-permission guards BEFORE any FFat operation!
  galleryFs.bindStorageGuard(&storageMgr);
  audioFs.bindStorageGuard(&storageMgr);
  // v43.9.4: Try 3x non-destructive FFat mounts first (preserves 100% of healthy Polaroids & audio);
  // ONLY if all 3 fail on a writable flash partition (e.g., blank, WL-only tail, factory demo residue,
  // or unmountable FAT), auto-initialize cleanly on boot so Polaroids & audio work out of the box!
  const bool ffatOk = storageMgr.begin(ffatBackend, aquarium::StorageManager::DefaultMaxRetries, true);
  guide.setStorageFault(!storageMgr.isMounted());
  Serial.printf("aquarium storage mount ok=%d state=%s(%s) outcome=%s tries=%u used=%uKB/%uKB free=%uKB\n",
                ffatOk ? 1 : 0,
                aquarium::storageStateAscii(storageMgr.currentState()),
                aquarium::storageStateZh(storageMgr.currentState()),
                aquarium::storageInitOutcomeAscii(storageMgr.lastInitOutcome()),
                unsigned(storageMgr.lastMountAttempts()),
                unsigned(storageMgr.usedKb()), unsigned(storageMgr.totalKb()), unsigned(storageMgr.freeKb()));
  if (frame) {
    aquarium::drawBootProgressScreen(frame, 0.62f, 1, &scene);
    LCD_DrawLandscape(frame);
  }
  polaroidMutex.create();
  jukePsramBuf = static_cast<uint8_t *>(heap_caps_malloc(aquarium::AudioFlashStore::MaxTrackBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  sfxPsramBuf = static_cast<uint8_t *>(heap_caps_malloc(aquarium::AudioFlashStore::MaxSfxBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (storageMgr.canRead()) {
    const auto bootRecMode = storageMgr.recommendedRecoveryMode();
    // v43.9.3 (B11+B17+B30): Boot-time candidate-preserving audio recovery + live per-slot diagnostics!
    lastAudioRecovery = aquarium::recoverAllAudioSlots(audioFs, bootRecMode);
    audioDiag.noteRecoveryComplete(audioFs, lastAudioRecovery);
    if (lastAudioRecovery.restoredFromBak || lastAudioRecovery.promotedFromTmp ||
        lastAudioRecovery.cleanedTempFiles || lastAudioRecovery.failedRecoveries || lastAudioRecovery.hadIoError) {
      Serial.printf("aquarium boot audio recovery mode=%s valid=%u bak=%u tmp=%u cleaned=%u fail=%u io=%d\n",
                    bootRecMode == aquarium::RecoveryMode::RepairAllowed ? "REPAIR" : "INSPECT",
                    unsigned(lastAudioRecovery.validSlots), unsigned(lastAudioRecovery.restoredFromBak),
                    unsigned(lastAudioRecovery.promotedFromTmp), unsigned(lastAudioRecovery.cleanedTempFiles),
                    unsigned(lastAudioRecovery.failedRecoveries), lastAudioRecovery.hadIoError ? 1 : 0);
    }
    // v43.9.1 (B12+B13+B17): Non-destructive cold boot A/B CRC32 metadata index load (<5ms)!
    bool galleryBootOk = false;
    if (polaroidMutex.valid()) {
      aquarium::FreeRtosScopedMutex lk(&polaroidMutex, 1000u);
      if (lk) {
        resetPolaroidCacheLocked();
        galleryBootOk = galleryIndex.loadAndRecover(galleryFs, bootRecMode);
        polaroidGalleryCount.store(galleryIndex.count(), std::memory_order_release);
      }
    }
    Serial.printf("aquarium gallery loaded ok=%d state=%s health=%s count=%u bad=%u orphan=%u shots=%lu gen=%lu\n",
                  galleryBootOk ? 1 : 0,
                  aquarium::galleryStateAscii(galleryIndex.galleryState()),
                  aquarium::galleryHealthAscii(galleryIndex.indexHealth()),
                  unsigned(polaroidGalleryCount.load(std::memory_order_acquire)),
                  unsigned(galleryIndex.corruptPhotoCount()),
                  unsigned(galleryIndex.orphanPhotoFileCount()),
                  (unsigned long)galleryIndex.totalShots(),
                  (unsigned long)galleryIndex.generation());
    if (audioStore.begin(&storageMgr)) {
      if (audioStore.isPackBaked()) {
        audioPackReadyFlag.store(true, std::memory_order_release);
      } else if (storageMgr.canAutoGenerateAssets()) {
        audioBakerStopReq.store(false, std::memory_order_release);
        audioBakerRunning.store(true, std::memory_order_release);
        if (xTaskCreatePinnedToCore(audioBakerTask, "aq_abake", 4096, nullptr, 1, nullptr, 0) != pdPASS) {
          audioBakerRunning.store(false, std::memory_order_release);
          Serial.println("aquarium audioBakerTask create failed!");
        }
      }
    }
  } else {
    Serial.printf("aquarium storage degraded (%s): running core aquarium without FFat writes (no auto-format!)\n",
                  aquarium::storageStateAscii(storageMgr.currentState()));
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
      } else {
        vSemaphoreDelete(lcdStartSem);
        vSemaphoreDelete(lcdDoneSem);
        lcdStartSem = nullptr;
        lcdDoneSem = nullptr;
      }
    } else {
      if (lcdStartSem) { vSemaphoreDelete(lcdStartSem); lcdStartSem = nullptr; }
      if (lcdDoneSem) { vSemaphoreDelete(lcdDoneSem); lcdDoneSem = nullptr; }
    }
  }
  if (frame) {
    aquarium::drawBootProgressScreen(frame, 0.90f, 2, &scene);
    LCD_DrawLandscape(frame);
  }
  Wire.begin(11, 10, 400000); // 400 kHz Fast-Mode I2C for QMI8658C IMU & PCF85063A RTC (cuts per-frame IMU read 4x!)
  Wire.setTimeOut(10);
  const bool imuBootOk = imu.begin();
  imuRecovery.onBootInit(imuBootOk, millis());
  lastLoggedImuState = imuRecovery.state();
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
  if (storageMgr.isReadable() && polaroidGalleryCount.load(std::memory_order_acquire) > 0u && polaroidMutex.valid()) {
    polaroidBgStopReq.store(false, std::memory_order_release);
    polaroidBgLoading.store(true, std::memory_order_release);
    if (xTaskCreatePinnedToCore(polaroidLazyLoadTask, "aq_pload", 4096, nullptr, tskIDLE_PRIORITY, nullptr, 0) != pdPASS) {
      polaroidBgLoading.store(false, std::memory_order_release);
    }
  }
  Serial.printf("aquarium imu=%s axes=%d,%d audio=%s muted=%d vol=%u ambient=%d fish=%u vbat=%.2fV pct=%d usb=%d key_boot=%d\n",
                imuRecovery.isReady() ? "QMI8658C" : "unavailable", screenAxes.right, screenAxes.down,
                audioReady ? "PCM5101" : "unavailable", scene.isMuted(), scene.volume(), scene.isAmbientSound(),
                scene.fishCount(), pwr.voltage, int(pwr.percent), pwr.usbPowered ? 1 : 0, power.bootedFromBatteryKey() ? 1 : 0);
  const esp_partition_t *bootPart = esp_ota_get_running_partition();
  Serial.printf("aquarium boot fw=%s slot=%s setup_ms=%lu reset=%d(%s) psram=%u framebuffer=%s fcache=%d pcache=%d ffat=%s album=%u wake=%s touch=%s rtc_min=%d progress=%s\n",
                aquarium::FirmwareVersion,
                (bootPart && bootPart->label[0]) ? bootPart->label : "app0",
                (unsigned long)aquarium::diffMs(millis(), bootT0), esp_reset_reason(),
                aquarium::resetReasonName(static_cast<int>(esp_reset_reason())),
                unsigned(ESP.getPsramSize()),
                frame ? "ok" : "unavailable",
                0, propSpriteBuf != nullptr,
                aquarium::storageStateAscii(storageMgr.currentState()),
                unsigned(polaroidGalleryCount.load(std::memory_order_acquire)),
                aquarium::wakePolicyAscii(sleepCtrl.wakePolicy()),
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
        (imuRecovery.isReady() ? 32u : 0u));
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
  const bool parkVis = aquarium::park::parkIsForegroundVisible(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  const uint8_t uiModeCode = parkVis ? 7u
                           : guide.diagnosticsOpened() ? 4u
                           : guide.albumSlideshow() ? 5u
                           : guide.albumOpened() ? 3u
                           : guide.guideGridOpened() ? 6u
                           : guide.opened() ? 1u
                           : guide.settingsOpened() ? 2u : 0u;
  return static_cast<uint8_t>(uiModeCode | (static_cast<uint8_t>(scene.theme()) << 3));
}

static void enterScreenOffCleanly(const char *reason, aquarium::ScreenOffReason offReason,
                                  uint32_t nowMs, uint16_t fadeMs = 280) {
  Serial.printf("aquarium screen OFF (%s reason=%s policy=%s)\n",
                reason, aquarium::screenOffReasonAscii(offReason),
                aquarium::wakePolicyAscii(sleepCtrl.wakePolicy()));
  park.pause(); flushPark(true);
  sleepCtrl.enterScreenOff(offReason, nowMs);
  bootFadeActive = false;
  lastSleepImuAt.arm(nowMs);
  criticalBatSince.clear();
  touchWake.reset();
  motion.consumeDoubleKnock();
  motion.consumeGentleKnock();
  guide.cancel();
  dragGesture.cancel(scene);
  resetRawTouchEdge = true;
  suppressTouchUntilRelease = false;
  suppressReleaseSamples = 0;
  suppressTouchDeadline.clear();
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
  motion.clearGyroSlosh();
  if (imuRecovery.isHardwareInitialized()) {
    // Full QMI8658C power-down (CTRL7=0x00) when neither flip nor knock wake is active (UltraEco/LowBattery);
    // otherwise keep accelerometer-only (CTRL7=0x01) with gyro powered off.
    imu.setSensorsEnabled(sleepCtrl.needsImuInScreenOff(), false);
  }
  scene.resetWaterMotion();
  appliedBrightness = 0;
  appliedDuty10 = 0;
  waitLcdIdle();
  LCD_Sleep(true);
  enterSleepCpuClock();
}

static void wakeScreenCleanly(const char *reason, aquarium::WakeCause cause,
                              bool fromUsbStandby, uint32_t nowMs) {
  Serial.printf("aquarium screen ON (%s cause=%s)\n", reason, aquarium::wakeCauseAscii(cause));
  if (curBootTrace.magic == BootTraceMagic && curBootTrace.wakeMs == 0u) {
    curBootTrace.wakeMs = nowMs ? nowMs : 1u;
    curBootTrace.wakeReasonCode = encodeWakeReason(reason, fromUsbStandby);
  }
  const float awaySec = float(sleepCtrl.screenOffElapsedMs(nowMs)) / 1000.0f;
  sleepCtrl.noteWake(cause);
  criticalBatSince.clear();
  touchWake.reset();
  motion.resetForWake(cause == aquarium::WakeCause::FlipFaceUp);
  if (awaySec >= 20.0f || !park.active()) park.tilt.resetCalibration();
  smoothTiltX = smoothTiltY = 0.0f;
  scene.resetWaterMotion();
  guide.cancel();
  dragGesture.cancel(scene);
  resetRawTouchEdge = true;
  if (cause == aquarium::WakeCause::TouchDoubleTap || park.active()) {
    if (park.active()) park.armReleaseGuard();
    suppressTouchUntilRelease = true;
    suppressReleaseSamples = 0;
    suppressTouchDeadline.setAfter(nowMs, 1200UL);
  } else {
    suppressTouchUntilRelease = false;
    suppressReleaseSamples = 0;
    suppressTouchDeadline.clear();
  }
  restoreActiveCpuClock();
  lastActivityMs = nowMs;
  waitLcdIdle();
  if (fromUsbStandby) power.wakeFromUsbStandby();
  else power.setMode(aquarium::PowerMode::Active);
  if (imuRecovery.isHardwareInitialized()) {
    imu.setSensorsEnabled(true, true);
  }
  LCD_Sleep(false);
  // v28.1 Instant RTC clock/day-night/offline-eco sync + natural living catch-up BEFORE Frame 1 draws!
  updateDaylight(false);
  scene.prepareNaturalWake(awaySec);
  if (!guide.overlayOpen() && !park.active()) scene.greetOwnerOnWake();
  const auto pwr = power.status();
  scene.setPowerHint(pwr.percent, pwr.usbPowered, pwr.ecoMode);
  if (awaySec >= 3600.0f && !pwr.ecoMode && (wifiSsid[0] || wifiSsid2[0])) {
    pendingWakeNetSync = true;
  }
  if (frame) {
    if (park.active()) {
      if (aquarium::park::parkIsForegroundVisible(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging())) {
        park.draw(frame, scene);
      } else {
        aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup());
      }
    } else if (guide.diagnosticsOpened()) drawDiagnosticsOverlay(nowMs, pwr, pwr.ecoMode);
    else if (guide.albumOpened()) drawPolaroidAlbumOverlay();
    else if (guide.opened()) aquarium::drawFishGuide(frame, guide.page(), scene.time, guide.position(), &scene, guide.previewReaction(), guide.selectedWonderSlot(), polaroidGalleryCount.load(std::memory_order_acquire), guide.guideGridOpened(), guide.sceneryTab(), guide.previewYaw(), guide.previewPitch(), guide.previewSpinning());
    else if (guide.settingsOpened()) {
      guide.setStorageFault(!storageMgr.isMounted());
      aquarium::drawSettingsMenu(frame, scene, pwr, guide.settingsTab(), editClockMin, guide.clearCacheStage(), guide.clearCacheTimeFrac(), guide.touchShutdownHold(), static_cast<uint8_t>(sleepCtrl.wakePolicy()), guide.storageNeedsRepair(), guide.storageRepairStage(), guide.storageRepairTimeFrac());
    }
    else aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup());
    LCD_DrawLandscape(frame);
  }
  lastUiScreenKey = currentUiScreenKey();
  uiFadeStep = 0;
  uint8_t wakeBright = scene.brightness();
  if (!scene.isNightlightMode() && scene.isAutoDimEnabled() && !scene.isCurtainActive() && rtcMinutes >= 0 &&
      (!lastManualBrightAt.isArmed() || lastManualBrightAt.hasElapsed(nowMs, 1800000UL))) {
    wakeBright = aquarium::autoDimTargetBrightness(rtcMinutes, scene.dayBrightnessValue(), scene.nightBrightnessValue());
  }
  if (pwr.ecoMode && wakeBright > 50) wakeBright = 50;
  smoothTiltX = smoothTiltY = 0.0f;
  fadeBacklight(0.0f, float(wakeBright), 320);
  resumeAquariumAudioState();
  (void)ensureAudioBakerIfNeeded();
  lastFrameUs = micros();
}

__attribute__((noinline))
static void serviceScreenOffMode(uint32_t nowMs) {
  pollBackgroundNetSync();
  if (power.currentMode() == aquarium::PowerMode::ScreenOff) {
    // v28.2 Critical LiPo battery protection even while ScreenOff (silent save + power cut at <=5% for 10s)!
    static aquarium::ArmedTimestampMs lastSleepBatAt{};
    const auto spwrNow = power.status();
    if (!lastSleepBatAt.isArmed() || lastSleepBatAt.hasElapsed(nowMs, 500UL)) {
      lastSleepBatAt.arm(nowMs);
      if (spwrNow.criticalBattery) {
        if (!criticalBatSince.isArmed()) criticalBatSince.arm(nowMs);
        else if (criticalBatSince.hasElapsed(nowMs, 10000UL)) {
          executeSafeShutdown("critical_battery_sleep", true);
          criticalBatSince.clear();
          return;
        }
      } else {
        criticalBatSince.clear();
      }
    }
    // Gently monitor RTC for Bedside Sunrise Wake-Up Alarm even while ScreenOff!
    if (scene.isAlarmEnabled() && sleepCtrl.canWakeByAlarm(spwrNow.criticalBattery) &&
        aquarium::elapsedMs(nowMs, lastClockMs, 5000u)) {
      updateDaylight(false);
      scene.step(0.05f);
      if (scene.sunriseWakeNeeded()) {
        Serial.println("aquarium screen ON (bedside sunrise wake-up alarm!)");
        const float awaySec = float(sleepCtrl.screenOffElapsedMs(nowMs)) / 1000.0f;
        sleepCtrl.noteWake(aquarium::WakeCause::Alarm);
        motion.resetForWake(false);
        if (awaySec >= 20.0f || !park.active()) park.tilt.resetCalibration();
        smoothTiltX = smoothTiltY = 0.0f;
        scene.resetWaterMotion();
        scene.prepareNaturalWake(awaySec);
        guide.close();
        touchWake.reset();
        resetRawTouchEdge = true;
        aquarium::park::syncParkWithForeground(park, scene, parkObscuredByAlarm);
        restoreActiveCpuClock();
        lastActivityMs = nowMs;
        waitLcdIdle();
        power.setMode(aquarium::PowerMode::Active);
        if (imuRecovery.isHardwareInitialized()) {
          imu.setSensorsEnabled(true, true);
        }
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
        audio.setRainLevel(scene.rainAudioLevel());
        audio.setSnowLevel(scene.snowAudioLevel());
        audio.setWindLevel(scene.windAudioLevel());
        audio.setWhalePresence(scene.whaleAudioPresence());
        syncAirStoneAudioLevel();
        (void)ensureAudioBakerIfNeeded();
        lastFrameUs = micros();
        return;
      }
    }
    // B23: Allow low-power IMU sampling in Ready, TemporaryFailure, and Recovering states (NEVER skip
    // TemporaryFailure after a transient drop!), feeding outcomes back into imuRecovery with zero
    // sleep-time re-init or Wire reset storms.
    const bool needSleepImu = sleepCtrl.needsImuInScreenOff();
    const bool retryAllowed = !spwrNow.criticalBattery && !spwrNow.ecoMode &&
        sleepCtrl.wakePolicy() != aquarium::WakePolicy::UltraEco && needSleepImu;
    if (imuRecovery.pollSleepRecovery(nowMs, retryAllowed, [&]() { return imu.begin(false); })) {
      motion.clearTransientGestureEdges();
      lastSleepImuAt.arm(nowMs);
    }
    if (needSleepImu) {
      const auto sleepImuRes = aquarium::stepScreenOffImu(
          imuRecovery, sleepCtrl, motion, lastSleepImuAt, nowMs, ax, ay, az,
          [&](float &sx, float &sy, float &sz) { return imu.sample(sx, sy, sz); });
      if (sleepImuRes.rawOk) ++imuSamples;
      if (sleepImuRes.postureWake) {
        wakeScreenCleanly("flip wake (post-sleep)", aquarium::WakeCause::FlipFaceUp, false, nowMs);
        return;
      }
      if (sleepImuRes.flipWake || sleepImuRes.knockWake) {
        wakeScreenCleanly(sleepImuRes.flipWake ? "flip wake" : "double-knock wake",
                          sleepImuRes.flipWake ? aquarium::WakeCause::FlipFaceUp : aquarium::WakeCause::DoubleKnock,
                          false, nowMs);
        return;
      }
    }
    // v28.4 Low-power INT-driven Finger Double-Tap-to-Wake (idle fallback 250ms cuts I2C wakeups 80%; 40ms once Tap 1 lands!)
    static aquarium::ArmedTimestampMs lastSleepTouchAt{};
    const bool sleepArmed = sleepCtrl.canWakeByTouchDoubleTap(spwrNow.criticalBattery) &&
                            (sleepCtrl.screenOffElapsedMs(nowMs) >= 1200UL);
    const uint32_t touchCadenceMs = touchWake.waitingSecondTap(nowMs) ? 40UL : 250UL;
    if (touchReady && sleepArmed && !motion.faceDownSleeping() &&
        (digitalRead(CST3530_INT_PIN) == LOW || !lastSleepTouchAt.isArmed() || lastSleepTouchAt.hasElapsed(nowMs, touchCadenceMs))) {
      lastSleepTouchAt.arm(nowMs);
      if (Touch2_Read_Data()) {
        uint16_t rx = 0, ry = 0;
        uint8_t pts = 0;
        const bool down = Touch2_Get_XY(&rx, &ry, nullptr, &pts, 1) && pts > 0;
        aquarium::TouchPoint loc{};
        const bool validLoc = down && aquarium::landscapeTouch(rx, ry, loc);
        if (touchWake.update(validLoc, loc.x, loc.y, nowMs, sleepArmed, motion.faceDownSleeping())) {
          wakeScreenCleanly("touch double-tap wake", aquarium::WakeCause::TouchDoubleTap, false, nowMs);
          return;
        }
      }
    }
    // v43.9 (B04+B05+B08): Pure-Battery ESP32-S3 Hardware Light Sleep governed by SleepWakeController!
    const bool pinsIdle = (digitalRead(aquarium::power_hw::PinKeyBat) == HIGH) &&
                          (!touchReady || motion.faceDownSleeping() || digitalRead(CST3530_INT_PIN) == HIGH);
    if (sleepCtrl.shouldEnterLightSleep(
            nowMs, spwrNow.usbPowered, usb_serial_jtag_is_connected(),
            spwrNow.criticalBattery,
            bgNetSyncRunning.load(std::memory_order_acquire) || pendingNetSync ||
                audioBakerRunning.load(std::memory_order_acquire) ||
                polaroidBgLoading.load(std::memory_order_acquire),
            touchWake.waitingSecondTap(nowMs), pinsIdle)) {
      feedWdt();
      const gpio_num_t latchPin = static_cast<gpio_num_t>(aquarium::power_hw::PinBatControl);
      gpio_hold_en(latchPin);
      esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
      const uint64_t pollUs = uint64_t(aquarium::wakePolicyLightSleepPollMs(sleepCtrl.wakePolicy())) * 1000ULL;
      esp_sleep_enable_timer_wakeup(pollUs); // 8s (< 15s WDT) for alarm, flip-poll & critical-battery checks
      gpio_wakeup_enable(static_cast<gpio_num_t>(aquarium::power_hw::PinKeyBat), GPIO_INTR_LOW_LEVEL);
      if (touchReady && !motion.faceDownSleeping()) {
        gpio_wakeup_enable(static_cast<gpio_num_t>(CST3530_INT_PIN), GPIO_INTR_LOW_LEVEL);
      }
      esp_sleep_enable_gpio_wakeup();
      esp_light_sleep_start();
      esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
      gpio_hold_dis(latchPin);
      const uint32_t wakeNowMs = millis();
      monoClock.updateMs(wakeNowMs);
      lastSleepImuAt.arm(wakeNowMs);
      feedWdt();
      const esp_sleep_wakeup_cause_t wc = esp_sleep_get_wakeup_cause();
      if (wc == ESP_SLEEP_WAKEUP_GPIO) {
        // Defer re-entering Light Sleep briefly so Key_BAT debounce & finger double-tap-to-wake run smoothly!
        sleepCtrl.onGpioWakeFromLightSleep(wakeNowMs);
      } else if (wc == ESP_SLEEP_WAKEUP_TIMER) {
        // B04 + B23: Immediately probe IMU posture after 8s timer wake whenever IMU can sample
        // (including TemporaryFailure / Recovering), updating imuRecovery without false wakes.
        if (aquarium::stepLightSleepTimerFlipProbe(
                imuRecovery, sleepCtrl, wakeNowMs, ax, ay, az,
                [&](float &sx, float &sy, float &sz) { return imu.sample(sx, sy, sz); })) {
          ++imuSamples;
        }
      }
      power.sampleBatteryAt(wakeNowMs);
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
  bool imuSampleOk = false;
  if (imuRecovery.canSample()) {
    if ((!imu.hasAccel() || !imu.hasGyro()) && imuRecovery.isHardwareInitialized()) {
      imu.setSensorsEnabled(true, true);
    }
    const bool rawOk = imu.sample6(ax, ay, az, gx, gy, gz);
    const auto prevSt = imuRecovery.state();
    imuSampleOk = imuRecovery.onSample(rawOk, nowMs);
    if (rawOk) {
      ++imuSamples;
      if (prevSt == aquarium::ImuState::Recovering && imuSampleOk) {
        // Promoted Recovering -> Ready after consecutive valid samples: ensure clean wake & output state.
        park.onHardwareImuReinit();
      }
    } else {
      ax = ay = az = gx = gy = gz = 0.0f;
    }
  }
  if (imuRecovery.isUnavailable()) {
    bool didBusReset = false;
    const bool reinitOk = imuRecovery.pollRecovery(
        nowMs, false, lowBatEco,
        [&]() { return imu.begin(); },
        [&]() { return probeRtcOnWire(); },
        [&]() {
          Wire.end();
          delay(4);
          Wire.begin(11, 10, 400000);
          Wire.setTimeOut(10);
        },
        &didBusReset);
    if (reinitOk) {
      motion.resetForWake(false);
      smoothTiltX = smoothTiltY = 0.0f;
      scene.resetWaterMotion();
      park.onHardwareImuReinit();
      Serial.printf("aquarium imu recovered (bus_reset=%d tries=%lu)\n",
                    didBusReset ? 1 : 0, (unsigned long)imuRecovery.diag(lowBatEco).recoveryAttempts);
    } else if (didBusReset) {
      Serial.printf("aquarium imu bus reset retry failed (backoff=%lums)\n",
                    (unsigned long)imuRecovery.diag(lowBatEco).currentBackoffMs);
    }
  }
  if (imuRecovery.state() != lastLoggedImuState) {
    lastLoggedImuState = imuRecovery.state();
    const auto id = imuRecovery.diag(lowBatEco);
    Serial.printf("aquarium imu state=%s fails=%u fail_ms=%lu tries=%lu ok=%lu backoff=%lums\n",
                  aquarium::imuStateAscii(id.state), unsigned(id.consecFails),
                  (unsigned long)id.failElapsedMs,
                  (unsigned long)id.recoveryAttempts, (unsigned long)id.recoverySuccesses,
                  (unsigned long)id.currentBackoffMs);
  }
  static bool prevParkVisible = false;
  static bool prevFullOverlay = false;
  const bool parkVisible = aquarium::park::parkIsForegroundVisible(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  const bool fullOverlay = guide.opened() || guide.settingsOpened() || guide.albumOpened() || guide.diagnosticsOpened();
  if ((prevParkVisible && !parkVisible) || (prevFullOverlay && !fullOverlay)) {
    motion.clearGyroSlosh();
    smoothTiltX = smoothTiltY = 0.0f;
    scene.resetWaterMotion();
  }
  prevParkVisible = parkVisible;
  prevFullOverlay = fullOverlay;
  if (imuSampleOk) {
    const float imuDt = std::min(dt, 0.06f);
    if (motion.update(ax, ay, az, imuDt, !parkVisible && !fullOverlay) && !park.active() && !fullOverlay) {
      scene.shake();
      ++shakeEvents;
      lastActivityMs = nowMs;
    }
    if (!park.active() && !fullOverlay && motion.repeatShake()) scene.onRepeatShake();
    if (imu.gyroReady(nowMs)) {
      motion.updateGyro(gx, gy, gz, imuDt);
    } else {
      motion.clearGyroSlosh();
    }
    if (parkVisible && park.motionGame()) park.sensor(aquarium::ScreenAxes::project(screenAxes.right,ax,ay),
       aquarium::ScreenAxes::project(screenAxes.down,ax,ay),az,
       motion.gyroRateDps(),imuDt,true);
    if (motion.faceDownSleeping() && !(parkVisible && park.playing())) {
      if (scene.isAlarmRinging()) {
        scene.dismissAlarm();
        Serial.println("aquarium sunrise alarm dismissed by flip");
      }
      enterScreenOffCleanly("flip face-down", aquarium::ScreenOffReason::FaceDown, nowMs, 260);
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
      } else if (guide.albumOpened() && !guide.albumSlideshow()) {
        const uint8_t gCnt = polaroidGalleryCount.load(std::memory_order_acquire);
        if (gCnt > 1u) {
          if (fadeFrame) {
            const uint16_t *prevImg = (lcdAsyncReady && frameZeroCopySwap && presentFrame) ? presentFrame : frame;
            memcpy(fadeFrame, prevImg, aquarium::W * aquarium::H * sizeof(uint16_t));
            uiFadeStep = 1;
          }
          albumIdx = uint8_t((albumIdx + gCnt + (wristFlick > 0 ? 1 : -1)) % gCnt);
          lastActivityMs = nowMs;
          if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::TapWater);
          Serial.printf("aquarium gyro wrist-flick album dir=%d idx=%u\n", int(wristFlick), unsigned(albumIdx));
        }
      }
    }
    if (scene.isAlarmRinging()) {
      if (motion.consumeDoubleKnock()) {
        scene.dismissAlarm();
        if (park.active()) park.armReleaseGuard();
        lastActivityMs = nowMs;
        Serial.println("aquarium sunrise alarm dismissed by double knock");
      } else if (motion.consumeGentleKnock()) {
        scene.dismissAlarm();
        if (park.active()) park.armReleaseGuard();
        lastActivityMs = nowMs;
        Serial.println("aquarium sunrise alarm dismissed by gentle knock");
      }
    }
    if (!park.active() && !guide.overlayOpen()) {
      if (motion.consumeSnowglobe()) {
        scene.triggerSnowglobe();
        lastActivityMs = nowMs;
      } else if (motion.consumeDoubleKnock()) {
        scene.onDeskKnock();
        lastActivityMs = nowMs;
      } else if (motion.consumeGentleKnock()) {
        scene.gentleGlassKnock();
        lastActivityMs = nowMs;
      }
    } else {
      motion.consumeSnowglobe();
      motion.consumeDoubleKnock();
      motion.consumeGentleKnock();
    }
    if (parkVisible || fullOverlay) {
      smoothTiltX = smoothTiltY = 0.0f;
      scene.setTilt(0, 0);
      scene.setGyroSlosh(0, 0);
    } else {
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
    }
  } else if (imuRecovery.state() == aquarium::ImuState::TemporaryFailure && imuRecovery.consecFails() < 6u) {
    // Hold smoothed tilt across a rare 1-5 frame transient I2C glitch instead of snapping to 0 and kicking slosh!
    scene.setGyroSlosh(0, 0);
  } else {
    smoothTiltX = smoothTiltY = 0.0f;
    scene.setTilt(0, 0);
    scene.setGyroSlosh(0, 0);
  }
  if (!imuSampleOk && parkVisible && park.motionGame()) park.sensor(0, 0, 0, 0, dt, false, imuRecovery.effectiveOutageMs());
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
  if (!bootAutoSyncDone && !bootFadeActive && totalFrames >= 12 &&
      !audioBakerRunning.load(std::memory_order_acquire)) {
    bootAutoSyncDone = true;
    if (syncEligible) {
      startBackgroundNetSync(9500);
    }
  } else if (pendingWakeNetSync && syncEligible && !park.active() && !guide.overlayOpen() && !dragGesture.captured()) {
    pendingWakeNetSync = false;
    startBackgroundNetSync(9500);
  } else if (!bootRetrySyncDone && bootAutoSyncDone && !bootSyncSucceededTime &&
             monoClock.uptimeMs(nowMs) >= 35000ULL &&
             syncEligible && !park.active() && !guide.overlayOpen() && !dragGesture.captured()) {
    bootRetrySyncDone = true;
    startBackgroundNetSync(10500);
  } else if (syncEligible && !park.active() && !guide.overlayOpen() && !dragGesture.captured() &&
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
    if (audioPackReadyFlag.load(std::memory_order_acquire) && !jukeAlarmLoaded) loadAlarmTrackNow();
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
    if (scene.ambientMode() == aquarium::AmbientMode::Jukebox && audioPackReadyFlag.load(std::memory_order_acquire)) {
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
  const bool parkFgVisible = aquarium::park::parkIsForegroundVisible(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  audio.setRainLevel(parkFgVisible ? 0.0f : scene.rainAudioLevel());
  audio.setSnowLevel(parkFgVisible ? 0.0f : scene.snowAudioLevel());
  audio.setWindLevel(parkFgVisible ? 0.0f : scene.windAudioLevel());
  audio.setWhalePresence(parkFgVisible ? 0.0f : scene.whaleAudioPresence());
  audio.setAirStoneLevel((!parkFgVisible && scene.propEnabled(aquarium::Scene::PropAirStone)) ? scene.airStoneLevel() : 0);
  for (;;) {
    aquarium::SoundEvent ev = aquarium::SoundEvent::None;
    float pan = 0.0f;
    if (!scene.popSoundEventEx(ev, pan)) break;
    if (parkFgVisible &&
        ev != aquarium::SoundEvent::PomodoroDone &&
        ev != aquarium::SoundEvent::ChimeBell &&
        ev != aquarium::SoundEvent::HydrateCue &&
        ev != aquarium::SoundEvent::SunriseAlarm) {
      continue;
    }
    audio.play(ev, pan);
  }
  {
    const int8_t ffx = scene.popPendingFfatSfx();
    if (ffx >= 0 && !parkFgVisible &&
        audioPackReadyFlag.load(std::memory_order_acquire) && !scene.isMuted() && scene.volume() > 0) {
      playFfatSfxNow(uint8_t(ffx));
    }
  }
  uint8_t baseBrightness = scene.brightness();
  if (!scene.isNightlightMode() && scene.isAutoDimEnabled() && !scene.isCurtainActive() && rtcMinutes >= 0 && !scene.sunriseWakeNeeded() &&
      (!lastManualBrightAt.isArmed() || lastManualBrightAt.hasElapsed(nowMs, 1800000UL))) {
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
  const uint8_t slideCnt = polaroidGalleryCount.load(std::memory_order_acquire);
  if (guide.albumSlideshow() && slideCnt > 1u && aquarium::elapsedMs(nowMs, albumSlideLastMs, 15000UL)) {
    albumSlideLastMs = nowMs;
    albumIdx = uint8_t((albumIdx + 1u) % slideCnt);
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
  if (!lastFpsHistAt.isArmed()) lastFpsHistAt.arm(nowMs);
  if (lastFpsHistAt.hasElapsed(nowMs, 1000UL)) {
    const uint32_t dtHist = lastFpsHistAt.elapsed(nowMs);
    const float instFps = float(fpsHistFrames * 1000.0) / float(dtHist > 0u ? dtHist : 1u);
    const int q = int(instFps * 2.0f + 0.5f);
    fpsHistBuf[fpsHistHead] = static_cast<uint8_t>(q < 0 ? 0 : (q > 120 ? 120 : q));
    fpsHistHead = static_cast<uint8_t>((fpsHistHead + 1u) % aquarium::HardwareDiagView::FpsHistCap);
    if (fpsHistCount < aquarium::HardwareDiagView::FpsHistCap) ++fpsHistCount;
    fpsHistFrames = 0;
    lastFpsHistAt.arm(nowMs);
  }
  if (!pwr.usbPowered && pwr.batteryPresent && pwr.percent >= 0 && pwr.percent <= 12 &&
      !scene.isMuted() && scene.volume() > 0 &&
      (!lastCritBatCueAt.isArmed() || lastCritBatCueAt.hasElapsed(nowMs, 180000UL))) {
    lastCritBatCueAt.arm(nowMs);
    audio.play(aquarium::SoundEvent::HydrateCue, 0.0f);
    Serial.printf("aquarium critical battery gentle cue pct=%d vbat=%.2fV\n", int(pwr.percent), pwr.voltage);
  }
}

__attribute__((noinline))
static void drawDiagnosticsOverlay(uint32_t nowMs, const aquarium::PowerStatus &pwr, bool lowBatEco) {
  aquarium::HardwareDiagView dv{};
  const uint32_t diffMs = aquarium::diffMs(nowMs, lastReportMs);
  const uint32_t winMs = diffMs > 0 ? diffMs : 1u;
  dv.fps = diagFps > 0.1f ? diagFps : (sampleFrames > 0 ? float(sampleFrames * 1000.0 / winMs) : 0.0f);
  dv.renderMs = diagRenderMs > 0 ? diagRenderMs
              : static_cast<uint16_t>((sampleFrames ? renderTotalUs / sampleFrames : 0) / 1000u);
  dv.spiMs = diagSpiMs > 0 ? diagSpiMs : static_cast<uint16_t>(lastLcdPushUs.load(std::memory_order_acquire) / 1000u);
  dv.freeHeapKb = ESP.getFreeHeap() / 1024u;
  dv.freePsramKb = ESP.getFreePsram() / 1024u;
  dv.albumCount = polaroidGalleryCount.load(std::memory_order_acquire);
  dv.ffatReady = storageMgr.isReadable();
  dv.ffatUsedKb = static_cast<uint16_t>(std::min<uint32_t>(65535u, storageMgr.usedKb()));
  dv.ffatTotalKb = static_cast<uint16_t>(std::min<uint32_t>(65535u, storageMgr.totalKb()));
  dv.audioPackReady = audioPackReadyFlag.load(std::memory_order_acquire);
  dv.customAudioCount = audioStore.totalCustomCount();
  strncpy(dv.storageStateCode, aquarium::storageStateAscii(storageMgr.currentState()), sizeof(dv.storageStateCode) - 1);
  dv.storageStateCode[sizeof(dv.storageStateCode) - 1] = '\0';
  strncpy(dv.galleryStateCode, aquarium::galleryStateAscii(galleryIndex.galleryState()), sizeof(dv.galleryStateCode) - 1);
  dv.galleryStateCode[sizeof(dv.galleryStateCode) - 1] = '\0';
  dv.corruptPhotos = galleryIndex.corruptPhotoCount();
  dv.indeterminateTx = galleryIndex.indeterminateCount();
  strncpy(dv.wakePolicyCode, aquarium::wakePolicyAscii(sleepCtrl.wakePolicy()), sizeof(dv.wakePolicyCode) - 1);
  dv.wakePolicyCode[sizeof(dv.wakePolicyCode) - 1] = '\0';
  dv.nvsFailCount = nvsTracker.stats().saveFailCount;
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
  const uint8_t gCnt = polaroidGalleryCount.load(std::memory_order_acquire);
  av.count = gCnt;
  if (gCnt > 0u) {
    if (albumIdx >= gCnt) albumIdx = 0u;
    av.index = albumIdx;
    av.pixels = getPolaroidSlot(albumIdx);
    av.meta = getPolaroidMeta(albumIdx);
  }
  av.confirmDelete = guide.albumDeleteArmed();
  av.slideshow = guide.albumSlideshow();
  av.clockMinutes = rtcMinutes;
  av.toastActive = scene.snapSavedBannerActive();
  av.toastNotice = static_cast<uint8_t>(scene.polaroidTxNotice());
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
  monoClock.updateMs(nowMs);
  if (bgNetSyncRunning.load(std::memory_order_acquire)) power.noteLoadBurst(nowMs, 4500UL);
  const auto powerEvent = power.update(nowMs);
  if (powerEvent == aquarium::PowerEvent::RequestShutdown) {
    restoreActiveCpuClock();
    executeSafeShutdown("long_press");
    lastFrameUs = micros();
    return;
  }
  if (powerEvent == aquarium::PowerEvent::WakeFromStandby) {
    wakeScreenCleanly("USB standby wake", aquarium::WakeCause::PowerKey, true, nowMs);
    return;
  }
  if (powerEvent == aquarium::PowerEvent::ToggleScreen) {
    lastActivityMs = nowMs;
    if (power.currentMode() == aquarium::PowerMode::Active) {
      // Ignore accidental boot-tail release bounces within 700ms of cold startup completing.
      if (aquarium::elapsedMs(nowMs, bootReadyMs, 700UL)) {
        enterScreenOffCleanly("short press", aquarium::ScreenOffReason::ManualKey, nowMs, 300);
      }
    } else if (power.currentMode() == aquarium::PowerMode::ScreenOff) {
      wakeScreenCleanly("short press", aquarium::WakeCause::PowerKey, false, nowMs);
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
  if (park.motionGame() && aquarium::park::parkIsForegroundVisible(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging()))
    lastActivityMs = nowMs;
  const uint32_t idleElapsedMs = aquarium::diffMs(nowMs, lastActivityMs);
  if (autoSleepMs > 0 && idleElapsedMs >= autoSleepMs) {
    enterScreenOffCleanly("auto idle sleep", aquarium::ScreenOffReason::AutoIdle, nowMs, 260);
    return;
  }

  // Auto-protect LiPo battery if voltage stays critically low (<=5%) on pure battery for 10s,
  // and enable hysteresis smart Eco Power-Saver (<=28% enter, >=33% or USB exit!).
  const auto pwr = power.status();
  const bool lowBatEco = pwr.ecoMode;
  scene.setPowerHint(pwr.percent, pwr.usbPowered, lowBatEco);
  if (pwr.criticalBattery) {
    if (!criticalBatSince.isArmed()) criticalBatSince.arm(nowMs);
    else if (criticalBatSince.hasElapsed(nowMs, 10000u)) {
      executeSafeShutdown("critical_battery");
      criticalBatSince.clear();
      return;
    }
  } else {
    criticalBatSince.clear();
  }

  reportRuntime(nowMs);
  if (!frame) {
    delay(100);
    return;
  }

  static uint32_t lastTouch = 0;
  const uint32_t now = micros();
  const bool batteryEcoIdle = !pwr.usbPowered && !guide.overlayOpen() && !park.active() &&
                              scene.activeWonder() == aquarium::WonderType::None &&
                              (nowMs - lastActivityMs >= 120000UL);
  const bool recentActPre = (nowMs - lastActivityMs < 4500UL) || park.playing() || dragGesture.captured() || guide.previewSpinning() || uiFadeStep > 0;
  const uint16_t pacePreMs = aquarium::adaptiveFrameIntervalMs(pwr.usbPowered, lowBatEco, recentActPre, scene.isNightlightMode() && !park.active());
  const uint32_t targetInterval = std::max<uint32_t>(
      batteryEcoIdle ? EcoFrameIntervalUs : FrameIntervalUs,
      uint32_t(pacePreMs) * 1000u);
  // Keep 5ms fast touch polling active both when CST3530 INT is LOW AND while finishing release debounce!
  const bool touchFastPoll = suppressTouchUntilRelease || (park.active() && park.needsTouchRelease()) || guide.isHeld() || dragGesture.captured() ||
                             (touchReady && digitalRead(CST3530_INT_PIN) == LOW);
  const uint32_t touchPeriodUs = touchFastPoll ? 5000u
                               : guide.previewSpinning() ? 8000u
                               : park.active() ? 10000u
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
                           suppressTouchUntilRelease ||
                           (park.active() && park.needsTouchRelease()) || guide.isHeld() || dragGesture.captured();
    if (!pinActive && remMs >= 4u) vTaskDelay(pdMS_TO_TICKS(4));
    else delay(1);
    return;
  }
  lastFrameUs = now;
  if (nowMs - lastClockMs >= 15000) updateDaylight(false);
  if (retryParkLoadIfNeeded(nowMs)) prevUnlockedHidden = scene.unlockedHidden;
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
      enterScreenOffCleanly("touch sleep", aquarium::ScreenOffReason::ManualTouch, nowMs, 300);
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
  // Render the current tank before advancing the fish. Never wait for the flash animation.
  if (scene.polaroidSnapReady()) {
    scene.consumeInstantSnap();
    waitLcdIdle();
    scene.draw(frame, false, true);
    const auto saveRes = savePolaroidSnapshot(frame, true);
    if (saveRes == aquarium::CommitResult::Success) {
      scene.setPolaroidTxNotice(aquarium::Scene::PolaroidTxNotice::SavedOk);
    } else if (saveRes == aquarium::CommitResult::Indeterminate) {
      scene.setPolaroidTxNotice(aquarium::Scene::PolaroidTxNotice::SaveIndeterminate);
      if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::CrabShy);
    } else {
      guide.setStorageFault(!storageMgr.isMounted());
      const bool unmounted = !storageMgr.isMounted();
      const bool recovering = !unmounted &&
                              ((!galleryIndex.canSave() && galleryIndex.galleryState() != aquarium::GalleryState::Uninitialized) ||
                               galleryIndex.lastFailReason() == aquarium::GalleryFailReason::NoSafeSlot);
      scene.setPolaroidTxNotice(unmounted
                                    ? aquarium::Scene::PolaroidTxNotice::StorageNotReady
                                    : recovering
                                          ? aquarium::Scene::PolaroidTxNotice::AlbumRecovering
                                          : aquarium::Scene::PolaroidTxNotice::SaveFailed);
      if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::CrabShy);
    }
  }
  const bool parkVisStep = aquarium::park::parkIsForegroundVisible(
      park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
  if (parkVisStep) scene.stepBackgroundOnly(dt);
  else scene.step(dt);
  const bool parkObscured = aquarium::park::syncParkWithForeground(park, scene, parkObscuredByAlarm);
  static bool prevPomoDoneInPark = false;
  const bool pomoDoneNow = scene.pomodoroDoneBannerActive();
  if (pomoDoneNow && !prevPomoDoneInPark && park.playing()) park.pause();
  prevPomoDoneInPark = pomoDoneNow;
  if (park.active()) {
    park.setDate(rtcDate.code(), clockSync.effectiveTimeSource());
    if (!parkObscured) {
      park.tick(dt);
      const auto parkSfx = park.consumeSound();
      if (parkSfx != aquarium::SoundEvent::None && !scene.isMuted() && scene.volume() > 0) {
        audio.play(parkSfx);
      }
    } else {
      park.consumeSound();
    }
  } else {
    // Still play exit-button click sound on the frame Park transitions to Closed;
    // when exiting with a Shop Rainbow Fairy Treat, play only the celebration chime cleanly!
    const auto parkSfx = park.consumeSound();
    if (park.consumeTankTreat()) {
      scene.dropFairyTreat(108.0f, 44.0f);
      scene.dropFairyTreat(160.0f, 38.0f);
      scene.dropFairyTreat(212.0f, 46.0f);
      if (!scene.isMuted() && scene.volume() > 0) audio.play(aquarium::SoundEvent::ChimeConcert);
    } else if (parkSfx != aquarium::SoundEvent::None && !parkObscured && !scene.isMuted() && scene.volume() > 0) {
      audio.play(parkSfx);
    }
  }
  flushPark();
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
  if (park.active()) {
    if (aquarium::park::parkIsForegroundVisible(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging())) {
      park.draw(frame, scene);
    } else {
      aquarium::drawAquarium(frame, scene, &pwr);
    }
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else if (guide.diagnosticsOpened()) {
    drawDiagnosticsOverlay(nowMs, pwr, lowBatEco);
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else if (guide.albumOpened()) {
    drawPolaroidAlbumOverlay();
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else if (guide.opened()) {
    aquarium::drawFishGuide(frame, guide.page(), scene.time, guide.position(), &scene, guide.previewReaction(), guide.selectedWonderSlot(), polaroidGalleryCount.load(std::memory_order_acquire), guide.guideGridOpened(), guide.sceneryTab(), guide.previewYaw(), guide.previewPitch(), guide.previewSpinning());
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else if (guide.settingsOpened()) {
    guide.setStorageFault(!storageMgr.isMounted());
    aquarium::drawSettingsMenu(frame, scene, pwr, guide.settingsTab(), editClockMin, guide.clearCacheStage(), guide.clearCacheTimeFrac(), guide.touchShutdownHold(), static_cast<uint8_t>(sleepCtrl.wakePolicy()), guide.storageNeedsRepair(), guide.storageRepairStage(), guide.storageRepairTimeFrac());
    if (pwr.shutdownHold > 0.01f) aquarium::drawPowerHoldOverlay(frame, pwr.shutdownHold);
  } else {
    const auto tp = guide.touchPosition();
    aquarium::drawAquarium(frame, scene, &pwr, guide.activePopup(), guide.pressedButton(),
                           guide.pinchChargeProgress(), tp.x, tp.y, guide.pinchSprinkling(), guide.popupEase());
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
  if (touchReady && (digitalRead(CST3530_INT_PIN) == LOW || suppressTouchUntilRelease || (park.active() && park.needsTouchRelease()) || guide.isHeld() || dragGesture.captured())) {
    lastTouch = end;
    pollTouch();
  }
  renderTotalUs += renderEnd - renderStart;
  transferTotalUs += syncUs;
  const uint32_t workMs = (end - now) / 1000;
  ++workHistogram[workMs < 100 ? workMs : 100];
  ++totalFrames;
  ++sampleFrames;
  if (otaConfirmPending && totalFrames >= 15u && aquarium::elapsedMs(nowMs, bootReadyMs, 5000UL)) {
    bool otaCleared = true;
    if (progressReady) {
      otaCleared = (progressStore.putUChar("ota_pend", 0u) == 1u) &&
                   (progressStore.putUChar("ota_tries", 0u) == 1u);
      noteDirectNvsWrite(otaCleared, "ota_confirm");
    }
    if (otaCleared) {
      otaConfirmPending = false;
      Serial.println("aquarium OTA confirmed healthy!");
    } else {
      bootReadyMs = nowMs; // Retry confirmation in 5s instead of looping every frame
    }
  }
  // Adaptive Eco-FPS pacing + v22.0 Pure-Battery Smart CPU Scaling (80 / 160 / 240 MHz)!
  const bool recentAct = (nowMs - lastActivityMs < 4500UL) || park.playing() || dragGesture.captured() || guide.previewSpinning() || uiFadeStep > 0;
  const bool netBusy = bgNetSyncRunning.load(std::memory_order_acquire) || pendingNetSync || pendingWifiPortal || pendingPhoneStudio;
  const uint32_t wantCpuMhz = aquarium::recommendedActiveCpuMhz(
      pwr.usbPowered, scene.isNightlightMode() && !park.active(), scene.pureView() == aquarium::PureViewMode::BigClock,
      lowBatEco, recentAct, guide.overlayOpen() || park.active(), netBusy);
  setActiveCpuClockMhz(wantCpuMhz);
}
