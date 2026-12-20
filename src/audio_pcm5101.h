#pragma once
#include <Arduino.h>
#include <driver/i2s_std.h>
#include "audio_synth.h"

namespace aquarium {

// Waveshare ESP32-S3-Touch-LCD-2.8 V2 onboard PCM5101 I2S DAC pins.
class Pcm5101Audio {
public:
    static constexpr gpio_num_t PinBclk = GPIO_NUM_48;
    static constexpr gpio_num_t PinLrc  = GPIO_NUM_38;
    static constexpr gpio_num_t PinDout = GPIO_NUM_47;

    bool begin() {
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
        // Pin lightweight audio synth task to Core 0 at priority 2 (above LCD SPI priority 1) for glitch-free audio.
        xTaskCreatePinnedToCore(&taskEntry, "aq_audio", 3072, this, 2, &taskHandle, 0);
        return true;
    }

    void setMuted(bool muted) { desiredMuted = muted; }
    void setVolume(uint8_t percent) { desiredVolume = percent > 100 ? 100 : percent; }
    void setAmbientEnabled(bool enabled) { desiredAmbientMode = enabled ? (desiredAmbientMode == AmbientMode::Off ? AmbientMode::OceanFlow : desiredAmbientMode) : AmbientMode::Off; }
    void setAmbientMode(AmbientMode mode) { desiredAmbientMode = mode; }
    void setNightAmbience(bool night) { desiredNight = night; }
    void setRainLevel(float level) { desiredRain = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level); }
    void setWhalePresence(float level) { desiredWhale = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level); }
    void setAirStoneLevel(uint8_t level) { desiredAirStone = level > 2 ? 2 : level; }
    void setTheme(TankTheme t) { desiredTheme = t; }
    bool isReady() const { return ready; }

    void stop() {
        if (!ready || stopped) return;
        stopped = true;
        desiredMuted = true;
        head = tail; // drop pending events
        vTaskDelay(pdMS_TO_TICKS(35));
        if (txChan) i2s_channel_disable(txChan);
    }

    void resume(bool muted) {
        if (!ready || !stopped) return;
        if (txChan) i2s_channel_enable(txChan);
        desiredMuted = muted;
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
    static constexpr uint8_t QueueCap = 16;
    i2s_chan_handle_t txChan = nullptr;
    TaskHandle_t taskHandle = nullptr;
    AudioSynth synth;
    volatile bool desiredMuted = false;
    volatile uint8_t desiredVolume = 70;
    volatile AmbientMode desiredAmbientMode = AmbientMode::OceanFlow;
    volatile TankTheme desiredTheme = TankTheme::Sunlit;
    volatile bool desiredNight = false;
    volatile float desiredRain = 0.0f;
    volatile float desiredWhale = 0.0f;
    volatile uint8_t desiredAirStone = 0;
    volatile bool stopped = false;
    volatile uint8_t head = 0, tail = 0;
    SoundEvent queue[QueueCap]{};
    int8_t queuePan[QueueCap]{};
    int16_t pcm[ChunkFrames * 2]{};
    bool ready = false;

    static void taskEntry(void *arg) {
        static_cast<Pcm5101Audio *>(arg)->run();
    }

    void run() {
        for (;;) {
            if (stopped) {
                vTaskDelay(pdMS_TO_TICKS(25));
                continue;
            }
            synth.setMuted(desiredMuted);
            synth.setVolume(desiredVolume);
            synth.setAmbientMode(desiredAmbientMode);
            synth.setTheme(desiredTheme);
            synth.setNightAmbience(desiredNight);
            synth.setRainLevel(desiredRain);
            synth.setWhalePresence(desiredWhale);
            synth.setAirStoneLevel(desiredAirStone);
            while (tail != head) {
                const SoundEvent ev = queue[tail];
                const float pan = float(queuePan[tail]) * (1.0f / 64.0f);
                tail = (tail + 1) % QueueCap;
                synth.trigger(ev, pan);
            }
            if (synth.shouldStream()) {
                synth.renderStereo(pcm, ChunkFrames);
                size_t written = 0;
                i2s_channel_write(txChan, pcm, sizeof(pcm), &written, pdMS_TO_TICKS(50));
            } else {
                // Feed one silent chunk after voices end to keep DAC quiet, then idle lightly.
                memset(pcm, 0, sizeof(pcm));
                size_t written = 0;
                i2s_channel_write(txChan, pcm, sizeof(pcm), &written, pdMS_TO_TICKS(30));
                vTaskDelay(pdMS_TO_TICKS(15));
            }
        }
    }
};

}
