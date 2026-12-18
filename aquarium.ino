#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_random.h>
#include "Display_ST7789.h"
#include "Touch_CST3530.h"
#include "src/scene.h"
#include "src/daylight.h"
#include "src/fish_guide.h"
#include "src/grass_drag.h"
#include "src/progress_state.h"
#include "src/motion.h"
#include "src/qmi_motion.h"

static aquarium::Scene scene;
static aquarium::FishGuide guide;
static aquarium::AquariumDragGesture dragGesture;
static Preferences progressStore;
static bool progressReady;
static uint8_t appliedBrightness;
static bool progressDirty;
static uint32_t recordedMeals;
static uint32_t lastSaveMs;
static uint16_t *frame;
static bool touchReady;
static bool imuReady;
static QmiMotion imu;
static aquarium::MotionInput motion;
static aquarium::ScreenAxes screenAxes;
static int8_t pendingRight;
static uint32_t touchEvents;
static uint32_t imuSamples;
static uint32_t shakeEvents;
static float ax, ay, az;
static uint32_t lastFrameUs;
static uint32_t lastClockMs;
static int rtcMinutes = -1;
static uint32_t lastReportMs;
static uint32_t totalFrames;
static uint32_t sampleFrames;
static uint32_t renderTotalUs;
static uint32_t transferTotalUs;
static constexpr uint32_t FrameIntervalUs = 33333;
static uint16_t workHistogram[101];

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
  for (const auto &fish : scene.fish) {
    sheltered += fish.activity == aquarium::FishActivity::Hidden;
    grass += fish.activity == aquarium::FishActivity::HiddenGrass;
    peeking += fish.activity == aquarium::FishActivity::PeekGrass;
  }
  Serial.printf(
      "aquarium uptime_ms=%lu frames=%lu fps=%.2f render_avg_us=%lu "
      "lcd_avg_us=%lu work_p95_ms%s%lu heap=%u psram_free=%u touch=%s taps=%lu rtc_min=%d imu_samples=%lu shakes=%lu accel=%.2f,%.2f,%.2f tilt=%.2f,%.2f sheltered=%u grass=%u peeking=%u quiet=%d brightness=%u\n",
      (unsigned long)nowMs, (unsigned long)totalFrames, sampleFrames * 1000.0 / elapsed,
      (unsigned long)(sampleFrames ? renderTotalUs / sampleFrames : 0),
      (unsigned long)(sampleFrames ? transferTotalUs / sampleFrames : 0),
      counted < threshold ? ">=" : "<=", (unsigned long)p95Bucket,
      ESP.getFreeHeap(), ESP.getFreePsram(), touchReady ? "CST3530" : "unavailable",
      (unsigned long)touchEvents, rtcMinutes, (unsigned long)imuSamples,
      (unsigned long)shakeEvents, ax, ay, az, motion.tiltX(), motion.tiltY(), sheltered, grass, peeking, scene.isQuiet(), appliedBrightness);
  lastReportMs = nowMs;
  sampleFrames = renderTotalUs = transferTotalUs = 0;
  memset(workHistogram, 0, sizeof(workHistogram));
}

static void pollTouch() {
  if (!touchReady) return;
  // Touch2_Get_XY consumes the current report. An I2C error is not a release.
  if (!Touch2_Read_Data()) return;
  uint16_t rawX, rawY;
  uint8_t points = 0;
  const bool pressed = Touch2_Get_XY(&rawX, &rawY, nullptr, &points, 1);
  aquarium::TouchPoint location{};
  if (pressed && !aquarium::landscapeTouch(rawX, rawY, location)) return;
  const bool wasOpen = guide.opened();
  const unsigned oldPage = guide.page();
  const bool wasCapturingShelter = dragGesture.captured();
  if (dragGesture.sample(scene, pressed ? &location : nullptr, !guide.opened())) {
    if (!wasCapturingShelter && dragGesture.captured()) {
      Serial.println(dragGesture.dragging()
          ? "shelter drag started; release to settle"
          : "shelter/grass touch captured; move to drag");
    }
    return;
  }
  using Action = aquarium::FishGuide::Action;
  const Action action = guide.sample(pressed ? &location : nullptr, millis());
  if (action == Action::ToggleQuiet) {
    scene.setQuiet(!scene.isQuiet());
    const bool saved = progressReady && progressStore.putBool("quiet", scene.isQuiet()) == 1;
    Serial.printf("aquarium quiet=%d saved=%d\n", scene.isQuiet(), saved);
  } else if (action != Action::None) {
    ++touchEvents;
    const auto point = guide.feedingPoint();
    if (action == Action::Single && scene.interactFish(point.x, point.y)) {
      Serial.printf("fish interaction at %d,%d\n", point.x, point.y);
    } else {
      const unsigned pellets = action == Action::Pinch
          ? scene.scatterFood(point.x, point.y)
          : static_cast<unsigned>(scene.feed(point.x, point.y));
      Serial.printf("touch landscape=%d,%d feeding=%s pellets=%u\n", point.x, point.y,
                    action == Action::Pinch ? "pinch" : "tap", pellets);
    }
  }
  if (wasOpen != guide.opened() || oldPage != guide.page()) {
    Serial.printf("guide open=%d species=%u\n", guide.opened(), guide.page() + 1);
  }
  if (oldPage != guide.page() && progressReady) {
    const bool saved = progressStore.putUInt("guide_page", guide.page()) == sizeof(uint32_t);
    Serial.printf("guide page saved=%d page=%u\n", saved, guide.page() + 1);
  }
}

static bool loadProgress() {
  progressReady = progressStore.begin("aquarium", false);
  if (progressReady) {
    scene.setQuiet(progressStore.getBool("quiet", false), true);
    guide.setPage(progressStore.getUInt("guide_page", 0));
    aquarium::ScreenAxes stored;
    if (progressStore.getBytesLength("imu_axes") == sizeof(stored)) {
      progressStore.getBytes("imu_axes", &stored, sizeof(stored));
    }
    if (motion.setAxes(stored)) screenAxes = stored;
  }
  if (!progressReady) return false;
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

static void saveProgressIfDue(uint32_t now) {
  if (!progressReady || !progressDirty || now - lastSaveMs < 10000) return;
  lastSaveMs = now;
  aquarium::ProgressRecord record;
  aquarium::encodeProgress(scene, record);
  if (progressStore.putBytes("progress", record, sizeof(record)) == sizeof(record)) {
    progressDirty = false;
    Serial.printf("aquarium progress saved meals=%lu\n", (unsigned long)scene.meals);
  } else {
    Serial.println("aquarium progress save failed");
  }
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

static void pollImuCalibration() {
  if (!imuReady || !Serial.available()) return;
  const int command = Serial.read();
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

static void updateDaylight() {
  uint8_t control;
  uint8_t time[3];
  if (rtcRead(0, &control, 1) && !(control & 0x22) && rtcRead(4, time, sizeof(time))) {
    rtcMinutes = aquarium::clockMinutes(time[0], time[1], time[2]);
  } else {
    rtcMinutes = -1;
  }
  scene.setDaylight(aquarium::daylightForClock(rtcMinutes));
  lastClockMs = millis();
}

void setup() {
  Serial.begin(115200);
  scene = aquarium::Scene(esp_random());
  const bool restored = loadProgress();
  LCD_Init();
  frame = static_cast<uint16_t *>(heap_caps_malloc(
      aquarium::W * aquarium::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (frame) {
    aquarium::drawAquarium(frame, scene);
    LCD_DrawLandscape(frame);
    ++totalFrames;
    appliedBrightness = LCD_Backlight = scene.brightness();
    Backlight_Init();
  }
  touchReady = TOUCH2_Init();
  Wire.begin(11, 10, 100000); // Board RTC/IMU bus; touch uses Wire1.
  Wire.setTimeOut(10);
  imuReady = imu.begin();
  Serial.printf("aquarium imu=%s axes=%d,%d\n", imuReady ? "QMI8658C" : "unavailable",
                screenAxes.right, screenAxes.down);
  updateDaylight();
  Serial.printf("aquarium boot reset=%d psram=%u framebuffer=%s touch=%s progress=%s\n",
                esp_reset_reason(), ESP.getPsramSize(), frame ? "ok" : "unavailable",
                touchReady ? "CST3530" : "unavailable",
                restored ? "restored" : progressReady ? "default" : "unavailable");
  lastFrameUs = micros();
  lastReportMs = millis();
}

void loop() {
  reportRuntime(millis());
  if (!frame) {
    delay(100);
    return;
  }

  static uint32_t lastTouch = 0;
  const uint32_t now = micros();
  if (now - lastTouch >= (guide.opened() ? 13000u : FrameIntervalUs)) {
    lastTouch = now;
    pollTouch();
  }
  const uint32_t elapsed = now - lastFrameUs;
  if (elapsed < FrameIntervalUs) {
    delay(1);
    return;
  }
  lastFrameUs = now;
  if (millis() - lastClockMs >= 60000) updateDaylight();
  saveProgressIfDue(millis());
  const uint32_t renderStart = micros();
  const float dt = elapsed / 1000000.0f;
  if (imuReady && imu.sample(ax, ay, az)) {
    ++imuSamples;
    if (motion.update(ax, ay, az, dt)) {
      scene.shake();
      ++shakeEvents;
    }
    scene.setTilt(motion.tiltX(), motion.tiltY());
  } else {
    scene.setTilt(0, 0);
  }
  pollImuCalibration();
  guide.step(dt);
  scene.step(dt);
  const uint8_t brightness = scene.brightness();
  if (brightness != appliedBrightness) {
    Set_Backlight(brightness);
    appliedBrightness = brightness;
  }
  if (scene.meals != recordedMeals) {
    recordedMeals = scene.meals;
    progressDirty = true;
  }
  if (guide.opened()) {
    aquarium::drawFishGuide(frame, guide.page(), scene.time, guide.position());
  } else {
    aquarium::drawAquarium(frame, scene);
  }
  const uint32_t transferStart = micros();
  LCD_DrawLandscape(frame);
  const uint32_t end = micros();
  renderTotalUs += transferStart - renderStart;
  transferTotalUs += end - transferStart;
  const uint32_t workMs = (end - now) / 1000;
  ++workHistogram[workMs < 100 ? workMs : 100];
  ++totalFrames;
  ++sampleFrames;
}
