#pragma once
#include <Arduino.h>
#include <atomic>
#include <driver/i2s_std.h>
#include "audio_synth.h"
#include "audio_store.h"
#include "concurrency_guard.h"

namespace aquarium {

// Waveshare ESP32-S3-Touch-LCD-2.8 V2 onboard PCM5101 I2S DAC pins.
class Pcm5101Audio {
public:
    static constexpr gpio_num_t PinBclk = GPIO_NUM_48;
    static constexpr gpio_num_t PinLrc  = GPIO_NUM_38;
    static constexpr gpio_num_t PinDout = GPIO_NUM_47;

    bool begin() {
        if (ready) return true;
        if (!clipMutex.create()) return false;
        i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        chanCfg.dma_desc_num = 4;
        chanCfg.dma_frame_num = ChunkFrames;
        chanCfg.auto_clear = true;
        if (i2s_new_channel(&chanCfg, &txChan, nullptr) != ESP_OK) {
            clipMutex.destroy();
            return false;
        }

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
            clipMutex.destroy();
            return false;
        }
        // Pin lightweight audio synth + PSRAM ADPCM decoder task to Core 0 at priority 2 (above LCD SPI priority 1).
        if (xTaskCreatePinnedToCore(&taskEntry, "aq_audio", 4096, this, 2, &taskHandle, 0) != pdPASS) {
            taskHandle = nullptr;
            i2s_channel_disable(txChan);
            i2s_del_channel(txChan);
            txChan = nullptr;
            clipMutex.destroy();
            return false;
        }
        ready = true;
        return true;
    }

    void setMuted(bool muted) { desiredMuted.store(muted, std::memory_order_release); }
    void setVolume(uint8_t percent) { desiredVolume.store(percent > 100 ? 100 : percent, std::memory_order_release); }
    void setAmbientEnabled(bool enabled) {
        const auto cur = desiredAmbientMode.load(std::memory_order_acquire);
        desiredAmbientMode.store(enabled ? (cur == AmbientMode::Off ? AmbientMode::OceanFlow : cur) : AmbientMode::Off,
                                 std::memory_order_release);
    }
    void setAmbientMode(AmbientMode mode) { desiredAmbientMode.store(mode, std::memory_order_release); }
    void setNightAmbience(bool night) { desiredNight.store(night, std::memory_order_release); }
    void setLateNightSoft(bool soft) { desiredLateNightSoft.store(soft, std::memory_order_release); }
    void setRainLevel(float level) { desiredRain.store(level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level), std::memory_order_release); }
    void setSnowLevel(float level) { desiredSnow.store(level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level), std::memory_order_release); }
    void setWindLevel(float level) { desiredWind.store(level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level), std::memory_order_release); }
    void setWhalePresence(float level) { desiredWhale.store(level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level), std::memory_order_release); }
    void setAirStoneLevel(uint8_t level) { desiredAirStone.store(level > 2 ? 2 : level, std::memory_order_release); }
    void setTheme(TankTheme t) { desiredTheme.store(t, std::memory_order_release); }
    void setJukeboxForced(bool forced) { jukeForced.store(forced, std::memory_order_release); }
    bool isReady() const { return ready; }

    // Swaps active PSRAM-backed IMA-ADPCM jukebox/alarm buffer atomically (~2 us lock!).
    bool setJukeboxClip(const uint8_t *adpBytes, size_t lenBytes, bool loopPlayback, float gain = 0.85f) {
        if (!ready) return false;
        FreeRtosScopedMutex lk(&clipMutex, 40u);
        if (!lk) return false;
        jukePlayer.setClip(adpBytes, lenBytes, loopPlayback, gain);
        jukeCycleEnded.store(false, std::memory_order_release);
        return true;
    }

    bool stopJukeboxClip() {
        if (!ready) return true;
        FreeRtosScopedMutex lk(&clipMutex, 60u);
        if (!lk) return false;
        jukePlayer.stop();
        jukeCycleEnded.store(false, std::memory_order_release);
        return true;
    }

    bool stopSfxClip() {
        if (!ready) return true;
        FreeRtosScopedMutex lk(&clipMutex, 60u);
        if (!lk) return false;
        sfxPlayer.stop();
        return true;
    }

    // Plays a one-shot PSRAM-backed IMA-ADPCM fun soundboard / voice greeting clip mixed cleanly over BGM!
    bool triggerSfxClip(const uint8_t *adpBytes, size_t lenBytes, float gain = 0.92f) {
        if (!ready || stopped.load(std::memory_order_acquire) ||
            desiredMuted.load(std::memory_order_acquire) ||
            desiredVolume.load(std::memory_order_acquire) == 0u) return false;
        FreeRtosScopedMutex lk(&clipMutex, 40u);
        if (!lk) return false;
        sfxPlayer.setClip(adpBytes, lenBytes, false, gain);
        return true;
    }

    bool consumeJukeboxCycleEnded() {
        return jukeCycleEnded.exchange(false, std::memory_order_acq_rel);
    }

    void stop() {
        if (!ready || stopped.load(std::memory_order_acquire)) return;
        idleAck.store(false, std::memory_order_release);
        stopped.store(true, std::memory_order_release);
        desiredMuted.store(true, std::memory_order_release);
        // Wait for Core 0 audio task to exit any in-flight i2s_channel_write(..., 50ms),
        // drain queued events, and disable I2S DMA solely on Core 0 (single-owner I2S DMA)!
        for (int w = 0; w < 24 && !idleAck.load(std::memory_order_acquire); ++w) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }

    void resume(bool muted) {
        if (!ready || !stopped.load(std::memory_order_acquire)) return;
        desiredMuted.store(muted, std::memory_order_release);
        idleAck.store(false, std::memory_order_release);
        stopped.store(false, std::memory_order_release);
    }

    void play(SoundEvent ev, float pan = 0.0f) {
        if (!ready || stopped.load(std::memory_order_acquire) || ev == SoundEvent::None ||
            desiredMuted.load(std::memory_order_acquire) ||
            desiredVolume.load(std::memory_order_acquire) == 0u) return;
        const uint8_t curHead = head.load(std::memory_order_relaxed);
        const uint8_t next = static_cast<uint8_t>((curHead + 1u) % QueueCap);
        if (next == tail.load(std::memory_order_acquire)) return;
        queue[curHead] = ev;
        const float p = pan < -1.0f ? -1.0f : (pan > 1.0f ? 1.0f : pan);
        queuePan[curHead] = static_cast<int8_t>(p * 64.0f);
        head.store(next, std::memory_order_release);
    }

private:
    static constexpr size_t ChunkFrames = 512;
    static constexpr size_t SubFrames = 256;
    static constexpr uint8_t QueueCap = 16;
    i2s_chan_handle_t txChan = nullptr;
    TaskHandle_t taskHandle = nullptr;
    FreeRtosMutex clipMutex;
    AudioSynth synth;
    AdpStreamPlayer jukePlayer;
    AdpStreamPlayer sfxPlayer;
    std::atomic<bool> desiredMuted{false};
    std::atomic<uint8_t> desiredVolume{70};
    std::atomic<AmbientMode> desiredAmbientMode{AmbientMode::OceanFlow};
    std::atomic<TankTheme> desiredTheme{TankTheme::Sunlit};
    std::atomic<bool> desiredNight{false};
    std::atomic<bool> desiredLateNightSoft{false};
    std::atomic<float> desiredRain{0.0f};
    std::atomic<float> desiredSnow{0.0f};
    std::atomic<float> desiredWind{0.0f};
    std::atomic<float> desiredWhale{0.0f};
    std::atomic<uint8_t> desiredAirStone{0};
    std::atomic<bool> jukeForced{false};
    std::atomic<bool> jukeCycleEnded{false};
    std::atomic<bool> stopped{false};
    std::atomic<bool> i2sIdlePaused{false};
    std::atomic<bool> idleAck{false};
    uint16_t idleSilentTicks = 0;
    std::atomic<uint8_t> head{0}, tail{0};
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
            if (stopped.load(std::memory_order_acquire)) {
                // Drain queued events & disable I2S DMA strictly on Core 0 (single-owner DMA + idleSilentTicks)!
                tail.store(head.load(std::memory_order_acquire), std::memory_order_release);
                idleSilentTicks = 0;
                if (txChan && !i2sIdlePaused.load(std::memory_order_acquire)) {
                    if (i2s_channel_disable(txChan) == ESP_OK) {
                        i2sIdlePaused.store(true, std::memory_order_release);
                    }
                }
                idleAck.store(true, std::memory_order_release);
                vTaskDelay(pdMS_TO_TICKS(25));
                continue;
            }
            idleAck.store(false, std::memory_order_release);
            synth.setMuted(desiredMuted.load(std::memory_order_acquire));
            synth.setVolume(desiredVolume.load(std::memory_order_acquire));
            const auto ambMode = desiredAmbientMode.load(std::memory_order_acquire);
            synth.setAmbientMode(ambMode);
            synth.setTheme(desiredTheme.load(std::memory_order_acquire));
            synth.setNightAmbience(desiredNight.load(std::memory_order_acquire));
            synth.setLateNightSoft(desiredLateNightSoft.load(std::memory_order_acquire));
            synth.setRainLevel(desiredRain.load(std::memory_order_acquire));
            synth.setSnowLevel(desiredSnow.load(std::memory_order_acquire));
            synth.setWindLevel(desiredWind.load(std::memory_order_acquire));
            synth.setWhalePresence(desiredWhale.load(std::memory_order_acquire));
            synth.setAirStoneLevel(desiredAirStone.load(std::memory_order_acquire));
            uint8_t curTail = tail.load(std::memory_order_relaxed);
            while (curTail != head.load(std::memory_order_acquire)) {
                const SoundEvent ev = queue[curTail];
                const float pan = float(queuePan[curTail]) * (1.0f / 64.0f);
                curTail = static_cast<uint8_t>((curTail + 1u) % QueueCap);
                tail.store(curTail, std::memory_order_release);
                synth.trigger(ev, pan);
            }
            const bool wantJuke = (ambMode == AmbientMode::Jukebox || jukeForced.load(std::memory_order_acquire));
            bool hasJuke = false, hasSfx = false;
            {
                FreeRtosScopedMutex lk(&clipMutex, 8u);
                if (lk) {
                    hasJuke = wantJuke && jukePlayer.isActive();
                    hasSfx = sfxPlayer.isActive();
                }
            }
            if (synth.shouldStream(hasJuke || hasSfx)) {
                idleSilentTicks = 0;
                if (i2sIdlePaused.load(std::memory_order_acquire) && txChan) {
                    if (i2s_channel_enable(txChan) == ESP_OK) i2sIdlePaused.store(false, std::memory_order_release);
                }
                // Render in 2x256-frame sub-blocks to keep Core 0 stack decode scratch tiny (1 KB total)!
                for (size_t off = 0; off < ChunkFrames; off += SubFrames) {
                    const int16_t *jPtr = nullptr;
                    const int16_t *sPtr = nullptr;
                    float jGain = 0.0f, sGain = 0.0f;
                    {
                        FreeRtosScopedMutex lk(&clipMutex, 8u);
                        if (lk) {
                            if (wantJuke && jukePlayer.isActive()) {
                                if (jukePlayer.decodeBlock(jukeMono, SubFrames) > 0) {
                                    jPtr = jukeMono;
                                    jGain = jukePlayer.clipGain();
                                }
                                if (jukePlayer.consumeFinished()) jukeCycleEnded.store(true, std::memory_order_release);
                            }
                            if (sfxPlayer.isActive()) {
                                if (sfxPlayer.decodeBlock(sfxMono, SubFrames) > 0) {
                                    sPtr = sfxMono;
                                    sGain = sfxPlayer.clipGain();
                                }
                                sfxPlayer.consumeFinished();
                            }
                        }
                    }
                    synth.renderStereo(pcm + off * 2, SubFrames, jPtr, jGain, sPtr, sGain);
                }
                size_t written = 0;
                i2s_channel_write(txChan, pcm, sizeof(pcm), &written, pdMS_TO_TICKS(50));
            } else {
                // v22.0 True Auto-Idle I2S Power Gate:
                // Flush 2 zero chunks to keep DAC click-free, then disable I2S after ~1.5s of silence so PCM5101
                // enters hardware auto-mute/low-power standby (zero speaker hiss & zero DMA battery drain!).
                if (!i2sIdlePaused.load(std::memory_order_acquire)) {
                    if (idleSilentTicks < 2u) {
                        memset(pcm, 0, sizeof(pcm));
                        size_t written = 0;
                        i2s_channel_write(txChan, pcm, sizeof(pcm), &written, pdMS_TO_TICKS(30));
                    }
                    if (++idleSilentTicks >= 60u && txChan) {
                        if (i2s_channel_disable(txChan) == ESP_OK) i2sIdlePaused.store(true, std::memory_order_release);
                    }
                }
                vTaskDelay(pdMS_TO_TICKS(24));
            }
        }
    }
};

}
