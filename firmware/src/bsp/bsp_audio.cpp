#include "bsp_audio.h"
#include "bsp_pins.h"

#include <Arduino.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <math.h>

namespace bsp {

constexpr uint32_t SAMPLE_RATE = 22050;

static i2s_chan_handle_t s_txChan = nullptr;
static QueueHandle_t s_queue = nullptr;
static bool s_ready = false;
static bool s_enabled = true;
static uint8_t s_volume = 65;

static void playTone(float freqHz, uint16_t durationMs, float gain) {
    if (!s_txChan || gain <= 0.0f) return;
    constexpr size_t CHUNK_FRAMES = 256;
    int16_t buf[CHUNK_FRAMES * 2];  // stereo interleaved

    const uint32_t totalFrames = (SAMPLE_RATE * durationMs) / 1000;
    uint32_t frame = 0;
    const float phaseInc = 2.0f * 3.14159265f * freqHz / static_cast<float>(SAMPLE_RATE);
    float phase = 0.0f;

    while (frame < totalFrames) {
        size_t n = totalFrames - frame;
        if (n > CHUNK_FRAMES) n = CHUNK_FRAMES;
        for (size_t i = 0; i < n; ++i) {
            const uint32_t idx = frame + i;
            // Smooth attack/release envelope to eliminate speaker clicks
            float env = 1.0f;
            const uint32_t fadeFrames = SAMPLE_RATE / 80;  // ~12.5 ms
            if (idx < fadeFrames) {
                env = static_cast<float>(idx) / static_cast<float>(fadeFrames);
            } else if (idx > totalFrames - fadeFrames) {
                env = static_cast<float>(totalFrames - idx) / static_cast<float>(fadeFrames);
            }
            int16_t sample = static_cast<int16_t>(sinf(phase) * env * gain * 16000.0f);
            buf[i * 2] = sample;
            buf[i * 2 + 1] = sample;
            phase += phaseInc;
            if (phase > 6.2831853f) phase -= 6.2831853f;
        }
        size_t written = 0;
        i2s_channel_write(s_txChan, buf, n * 4, &written, pdMS_TO_TICKS(100));
        frame += n;
    }
}

static void playSilence(uint16_t durationMs) {
    if (!s_txChan) return;
    int16_t zeros[256] = {0};
    uint32_t remaining = (SAMPLE_RATE * durationMs) / 1000;
    while (remaining > 0) {
        size_t frames = remaining > 128 ? 128 : remaining;
        size_t written = 0;
        i2s_channel_write(s_txChan, zeros, frames * 4, &written, pdMS_TO_TICKS(50));
        remaining -= frames;
    }
}

static void audioTask(void*) {
    ChimeType req = ChimeType::None;
    while (true) {
        if (xQueueReceive(s_queue, &req, portMAX_DELAY) == pdTRUE) {
            if (!s_enabled || s_volume == 0 || !s_txChan) continue;
            const float gain = static_cast<float>(s_volume) / 100.0f;
            switch (req) {
                case ChimeType::TurnDing:
                    playTone(880.0f, 85, gain);
                    playSilence(25);
                    playTone(1174.66f, 130, gain);
                    break;
                case ChimeType::CameraAlert:
                    playTone(1396.9f, 70, gain);
                    playSilence(45);
                    playTone(1396.9f, 90, gain);
                    break;
                case ChimeType::Arrived:
                    playTone(659.25f, 85, gain);
                    playSilence(20);
                    playTone(880.0f, 85, gain);
                    playSilence(20);
                    playTone(1318.5f, 180, gain);
                    break;
                case ChimeType::Connected:
                    playTone(1046.5f, 75, gain * 0.7f);
                    break;
                default:
                    break;
            }
            playSilence(20);
        }
    }
}

bool audioInit() {
    i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    if (i2s_new_channel(&chanCfg, &s_txChan, nullptr) != ESP_OK) {
        Serial.println("[AUDIO] i2s_new_channel failed");
        return false;
    }

    i2s_std_config_t stdCfg{};
    stdCfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
    stdCfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    stdCfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    stdCfg.gpio_cfg.bclk = static_cast<gpio_num_t>(PIN_I2S_BCLK);
    stdCfg.gpio_cfg.ws   = static_cast<gpio_num_t>(PIN_I2S_LRCK);
    stdCfg.gpio_cfg.dout = static_cast<gpio_num_t>(PIN_I2S_DOUT);
    stdCfg.gpio_cfg.din  = I2S_GPIO_UNUSED;

    if (i2s_channel_init_std_mode(s_txChan, &stdCfg) != ESP_OK ||
        i2s_channel_enable(s_txChan) != ESP_OK) {
        Serial.println("[AUDIO] PCM5101 I2S init failed");
        return false;
    }

    s_queue = xQueueCreate(6, sizeof(ChimeType));
    xTaskCreatePinnedToCore(audioTask, "AudioTask", 3072, nullptr, 2, nullptr, 0);
    s_ready = true;
    Serial.println("[AUDIO] PCM5101 ready");
    return true;
}

void audioSetEnabled(bool enabled) { s_enabled = enabled; }
bool audioIsEnabled() { return s_enabled; }
void audioSetVolume(uint8_t percent) { s_volume = percent > 100 ? 100 : percent; }
uint8_t audioGetVolume() { return s_volume; }

void audioPlayChime(ChimeType type) {
    if (!s_ready || !s_queue || type == ChimeType::None) return;
    xQueueSend(s_queue, &type, 0);
}

}  // namespace bsp
