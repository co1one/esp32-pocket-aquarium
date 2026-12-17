#include <Arduino.h>
#include "Display_ST7789.h"
#include "src/scene.h"
#include <esp_heap_caps.h>
static aquarium::Scene scene;
static uint16_t *frame;
static uint32_t lastFrame;
void setup() {
  Serial.begin(115200);
  Backlight_Init();
  LCD_Init();
  frame=(uint16_t*)heap_caps_malloc(aquarium::W*aquarium::H*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!frame) Serial.println("PSRAM framebuffer allocation failed");
  lastFrame=millis();
}
void loop() {
  uint32_t now=millis();
  if(now-lastFrame<33) { delay(1); return; }
  float dt=(now-lastFrame)/1000.0f;
  lastFrame=now;
  if(!frame) { delay(1000); return; }
  scene.step(dt);
  scene.draw(frame);
  // Rotation and DMA-safe LCD transfer are not implemented yet.
}
