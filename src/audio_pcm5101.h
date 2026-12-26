#pragma once
#include <Arduino.h>
#include <driver/i2s_std.h>
#include "audio_synth.h"
#include "audio_store.h"

namespace aquarium {

// Waveshare ESP32-S3-Touch-LCD-2.8 V2 onboard PCM5101 I2S DAC pins.
class Pcm5101Audio {
public:
    static constexpr gpio_num_t PinBclk = GPIO_NUM_48;
    static constexpr gpio_num_t PinLrc  = GPIO_NUM_38;
    static constexpr gpio_num_t PinDout = GPIO_NUM_47;

    bool begin() {
        clipMutex = xSemaphoreCreateMutex();
        if (!clipMutex) return false;
        i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        chanCfg.dma_desc_num = 4;
        chanCfg.dma_frame_num = ChunkFrames;
        chanCfg.auto_clear = true;
        if (i2s_new_channel(&chanCfg, &txChan, nullptr) != ESP_OK) return false;

        i2s_std_config_t stdCfg = {
            .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AudioSynth::SampleRate),
            .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
            .gpio_cfg = {
                .mclk = I2S_GPIO_UNUSED,
                .bclk = PinBclk,
                .ws = PinLrc,
                .dout = PinDout,
                .din = I2S_GPIO_UNUSED,
                .invert_flags = {false, false, false},
            },
        };
        if (i2s_channel_init_std_mode(txChan, &stdCfg) != ESP_OK ||
            i2s_channel_enable(txChan) != ESP_OK) {
            i2s_del_channel(txChan);
            txChan = nullptr;
            return false;
        }
        ready = true;
        // Pin lightweight audio synth + PSRAM ADPCM decoder task to Core 0 at priority 2 (above LCD SPI priority 1).
        xTaskCreatePinnedToCore(&taskEntry, "aq_audio", 4096, this, 2, &taskHandle, 0);
        return true;
    }

    void setMuted(bool muted) { desiredMuted = muted; }
    void setVolume(uint8_t percent) { desiredVolume = percent > 100 ? 100 : percent; }
    void setAmbientEnabled(bool enabled) { desiredAmbientMode = enabled ? (desiredAmbientMode == AmbientMode::Off ? AmbientMode::OceanFlow : desiredAmbientMode) : AmbientMode::Off; }
    void setAmbientMode(AmbientMode mode) { desiredAmbientMode = mode; }
    void setNightAmbience(bool night) { desiredNight = night; }
    void setLateNightSoft(bool soft) { desiredLateNightSoft = soft; }
    void setRainLevel(float level) { desiredRain = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level); }
    void setSnowLevel(float level) { desiredSnow = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level); }
    void setWindLevel(float level) { desiredWind = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level); }
    void setWhalePresence(float level) { desiredWhale = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level); }
    void setAirStoneLevel(uint8_t level) { desiredAirStone = level > 2 ? 2 : level; }
    void setTheme(TankTheme t) { desiredTheme = t; }
    void setJukeboxForced(bool forced) { jukeForced = forced; }
    bool isReady() const { return ready; }

    // Swaps active PSRAM-backed IMA-ADPCM jukebox/alarm buffer atomically (~2 us lock!).
    void setJukeboxClip(const uint8_t *adpBytes, size_t lenBytes, bool loopPlayback, float gain = 0.85f) {
        if (!ready || !clipMutex) return;
        if (xSemaphoreTake(clipMutex, pdMS_TO_TICKS(40)) == pdTRUE) {
            jukePlayer.setClip(adpBytes, lenBytes, loopPlayback, gain);
            jukeCycleEnded = false;
            xSemaphoreGive(clipMutex);
        }
    }

    void stopJukeboxClip() {
        if (!ready || !clipMutex) return;
        if (xSemaphoreTake(clipMutex, pdMS_TO_TICKS(40)) == pdTRUE) {
            jukePlayer.stop();
            jukeCycleEnded = false;
            xSemaphoreGive(clipMutex);
        }
    }

    void stopSfxClip() {
        if (!ready || !clipMutex) return;
        if (xSemaphoreTake(clipMutex, pdMS_TO_TICKS(40)) == pdTRUE) {
            sfxPlayer.stop();
            xSemaphoreGive(clipMutex);
        }
    }

    // Plays a one-shot PSRAM-backed IMA-ADPCM fun soundboard / voice greeting clip mixed cleanly over BGM!
    void triggerSfxClip(const uint8_t *adpBytes, size_t lenBytes, float gain = 0.92f) {
        if (!ready || stopped || desiredMuted || desiredVolume == 0 || !clipMutex) return;
        if (xSemaphoreTake(clipMutex, pdMS_TO_TICKS(40)) == pdTRUE) {
            sfxPlayer.setClip(adpBytes, lenBytes, false, gain);
            xSemaphoreGive(clipMutex);
        }
    }

    bool consumeJukeboxCycleEnded() {
        if (!jukeCycleEnded) return false;
        jukeCycleEnded = false;
        return true;
    }

    void stop() {
        if (!ready || stopped) return;
        idleAck = false;
        stopped = true;
        desiredMuted = true;
        head = tail; // drop pending events
        // Wait for Core 0 audio task to exit any in-flight i2s_channel_write(..., 50ms) cleanly before disabling DMA!
        for (int w = 0; w < 20 && !idleAck; ++w) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        if (txChan && !i2sIdlePaused) {
            i2s_channel_disable(txChan);
            i2sIdlePaused = true;
        }
    }

    void resume(bool muted) {
        if (!ready || !stopped) return;
        desiredMuted = muted;
        idleSilentTicks = 0;
        idleAck = false;
        stopped = false;
    }

    void play(SoundEvent ev, float pan = 0.0f) {
        if (!ready || stopped || ev == SoundEvent::None || desiredMuted || desiredVolume == 0) return;
        const uint8_t next = (head + 1) % QueueCap;
        if (next == tail) return;
        queue[head] = ev;
        const float p = pan < -1.0f ? -1.0f : (pan > 1.0f ? 1.0f : pan);
        queuePan[head] = static_cast<int8_t>(p * 64.0f);
        head = next;
    }

private:
    static constexpr size_t ChunkFrames = 512;
    static constexpr size_t SubFrames = 256;
    static constexpr uint8_t QueueCap = 16;
    i2s_chan_handle_t txChan = nullptr;
    TaskHandle_t taskHandle = nullptr;
    SemaphoreHandle_t clipMutex = nullptr;
    AudioSynth synth;
    AdpStreamPlayer jukePlayer;
    AdpStreamPlayer sfxPlayer;
    volatile bool desiredMuted = false;
    volatile uint8_t desiredVolume = 70;
    volatile AmbientMode desiredAmbientMode = AmbientMode::OceanFlow;
    volatile TankTheme desiredTheme = TankTheme::Sunlit;
    volatile bool desiredNight = false;
    volatile bool desiredLateNightSoft = false;
    volatile float desiredRain = 0.0f;
    volatile float desiredSnow = 0.0f;
    volatile float desiredWind = 0.0f;
    volatile float desiredWhale = 0.0f;
    volatile uint8_t desiredAirStone = 0;
    volatile bool jukeForced = false;
    volatile bool jukeCycleEnded = false;
    volatile bool stopped = false;
    volatile bool i2sIdlePaused = false;
    volatile bool idleAck = false;
    uint16_t idleSilentTicks = 0;
    volatile uint8_t head = 0, tail = 0;
    SoundEvent queue[QueueCap]{};
    int8_t queuePan[QueueCap]{};
    int16_t pcm[ChunkFrames * 2]{};
    bool ready = false;

    static void taskEntry(void *arg) {
        static_cast<Pcm5101Audio *>(arg)->run();
    }

    void run() {
        int16_t jukeMono[SubFrames]{};
        int16_t sfxMono[SubFrames]{};
        for (;;) {
            if (stopped) {
                idleAck = true;
                vTaskDelay(pdMS_TO_TICKS(25));
                continue;
            }
            idleAck = false;
            synth.setMuted(desiredMuted);
            synth.setVolume(desiredVolume);
            synth.setAmbientMode(desiredAmbientMode);
            synth.setTheme(desiredTheme);
            synth.setNightAmbience(desiredNight);
            synth.setLateNightSoft(desiredLateNightSoft);
            synth.setRainLevel(desiredRain);
            synth.setSnowLevel(desiredSnow);
            synth.setWindLevel(desiredWind);
            synth.setWhalePresence(desiredWhale);
            synth.setAirStoneLevel(desiredAirStone);
            while (tail != head) {
                const SoundEvent ev = queue[tail];
                const float pan = float(queuePan[tail]) * (1.0f / 64.0f);
                tail = (tail + 1) % QueueCap;
                synth.trigger(ev, pan);
            }
            const bool wantJuke = (desiredAmbientMode == AmbientMode::Jukebox || jukeForced);
            bool hasJuke = false, hasSfx = false;
            if (clipMutex && xSemaphoreTake(clipMutex, pdMS_TO_TICKS(8)) == pdTRUE) {
                hasJuke = wantJuke && jukePlayer.isActive();
                hasSfx = sfxPlayer.isActive();
                xSemaphoreGive(clipMutex);
            }
            if (synth.shouldStream(hasJuke || hasSfx)) {
                idleSilentTicks = 0;
                if (i2sIdlePaused && txChan) {
                    if (i2s_channel_enable(txChan) == ESP_OK) i2sIdlePaused = false;
                }
                // Render in 2x256-frame sub-blocks to keep Core 0 stack decode scratch tiny (1 KB total)!
                for (size_t off = 0; off < ChunkFrames; off += SubFrames) {
                    const int16_t *jPtr = nullptr;
                    const int16_t *sPtr = nullptr;
                    float jGain = 0.0f, sGain = 0.0f;
                    if (clipMutex && xSemaphoreTake(clipMutex, pdMS_TO_TICKS(8)) == pdTRUE) {
                        if (wantJuke && jukePlayer.isActive()) {
                            if (jukePlayer.decodeBlock(jukeMono, SubFrames) > 0) {
                                jPtr = jukeMono;
                                jGain = jukePlayer.clipGain();
                            }
                            if (jukePlayer.consumeFinished()) jukeCycleEnded = true;
                        }
                        if (sfxPlayer.isActive()) {
                            if (sfxPlayer.decodeBlock(sfxMono, SubFrames) > 0) {
                                sPtr = sfxMono;
                                sGain = sfxPlayer.clipGain();
                            }
                            sfxPlayer.consumeFinished();
                        }
                        xSemaphoreGive(clipMutex);
                    }
                    synth.renderStereo(pcm + off * 2, SubFrames, jPtr, jGain, sPtr, sGain);
                }
                size_t written = 0;
                i2s_channel_write(txChan, pcm, sizeof(pcm), &written, pdMS_TO_TICKS(50));
            } else {
                // v22.0 True Auto-Idle I2S Power Gate:
                // Flush 2 zero chunks to keep DAC click-free, then disable I2S after ~1.5s of silence so PCM5101
                // enters hardware auto-mute/low-power standby (zero speaker hiss & zero DMA battery drain!).
                if (!i2sIdlePaused) {
                    if (idleSilentTicks < 2u) {
                        memset(pcm, 0, sizeof(pcm));
                        size_t written = 0;
                        i2s_channel_write(txChan, pcm, sizeof(pcm), &written, pdMS_TO_TICKS(30));
                    }
                    if (++idleSilentTicks >= 60u && txChan) {
                        if (i2s_channel_disable(txChan) == ESP_OK) i2sIdlePaused = true;
                    }
                }
                vTaskDelay(pdMS_TO_TICKS(24));
            }
        }
    }
};

}
