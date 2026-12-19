#include "Chime.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <new>

#include "bsp_board_extra.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace esp_brookesia::apps::chime {

namespace {

constexpr char TAG[] = "Chime";
constexpr int RINGS = 8;
constexpr int PAUSE_MS = 2500;
constexpr int SAMPLE_RATE = 24000;
constexpr int BLOCK = 240;    // 10 ms
constexpr int TASK_STACK = 4096;
constexpr float PEAK = 20000.0F;

struct Note {
    float frequency;
    int start_ms;
};
constexpr std::array<Note, 3> NOTES = {{{659.26F, 0}, {783.99F, 180}, {1046.50F, 360}}};
constexpr int LENGTH_MS = 1300;

std::atomic<int> s_rings{0};
std::atomic<bool> s_alive{false};

// Seno que se apaga, calculado a partir de las dos muestras anteriores: llamar a sinf() y expf() por cada
// muestra no da el tiempo real en la placa y la campanilla sale entrecortada.
class Tone {
public:
    Tone(float frequency, float gain)
    {
        const float angle = 6.2831853F * frequency / SAMPLE_RATE;
        const float decay = expf(-5.0F / SAMPLE_RATE);
        _a = 2.0F * decay * cosf(angle);
        _b = -decay * decay;
        _current = gain * decay * sinf(angle);
    }
    float next()
    {
        const float value = _previous;
        const float following = _a * _current + _b * _previous;
        _previous = _current;
        _current = following;
        return value;
    }

private:
    float _a;
    float _b;
    float _previous = 0.0F;
    float _current;
};

void play()
{
    if (bsp_extra_audio_session_acquire(BSP_EXTRA_AUDIO_OWNER_ALARM) != ESP_OK) {
        return;    // ocupado: se reintenta en la próxima vuelta
    }
    std::unique_ptr<int16_t[]> block(new (std::nothrow) int16_t[BLOCK * 2]);
    esp_err_t result = block ? bsp_extra_codec_set_fs(SAMPLE_RATE, 16, I2S_SLOT_MODE_STEREO) : ESP_ERR_NO_MEM;
    // Los últimos 100 ms son silencio, para que no se corte el final.
    const int total = SAMPLE_RATE / 1000 * (LENGTH_MS + 100);
    std::array<std::array<Tone, 2>, NOTES.size()> tones = {{
        {Tone(NOTES[0].frequency, 0.8F), Tone(2 * NOTES[0].frequency, 0.2F)},
        {Tone(NOTES[1].frequency, 0.8F), Tone(2 * NOTES[1].frequency, 0.2F)},
        {Tone(NOTES[2].frequency, 0.8F), Tone(2 * NOTES[2].frequency, 0.2F)},
    }};
    for (int index = 0; result == ESP_OK && index < total && s_rings.load() > 0; index += BLOCK) {
        for (int i = 0; i < BLOCK; ++i) {
            const int sample = index + i;
            float value = 0.0F;
            for (size_t n = 0; n < NOTES.size(); ++n) {
                if (sample >= NOTES[n].start_ms * (SAMPLE_RATE / 1000)) {
                    value += tones[n][0].next() + tones[n][1].next();
                }
            }
            const float fade = std::clamp((LENGTH_MS * (SAMPLE_RATE / 1000) - sample) / (SAMPLE_RATE / 10.0F), 0.0F, 1.0F);
            block[i * 2] = block[i * 2 + 1] = static_cast<int16_t>(PEAK * std::clamp(0.55F * value * fade, -1.0F, 1.0F));
        }
        size_t written = 0;
        result = bsp_extra_i2s_write(block.get(), BLOCK * 2 * sizeof(int16_t), &written, 200);
    }
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Playback failed: %s", esp_err_to_name(result));
    }
    bsp_extra_codec_mute_set(true);
    bsp_extra_codec_dev_stop();
    bsp_extra_audio_session_release(BSP_EXTRA_AUDIO_OWNER_ALARM);
}

void task(void *)
{
    do {
        while (s_rings.load() > 0) {
            play();
            s_rings.fetch_sub(1);
            for (int waited = 0; waited < PAUSE_MS && s_rings.load() > 0; waited += 50) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }
        }
        s_alive.store(false);
        // Un start() justo antes de la línea anterior no creó otra tarea: lo atiende esta.
    } while (s_rings.load() > 0 && !s_alive.exchange(true));
    vTaskDelete(nullptr);
}

} // namespace

void start()
{
    s_rings.store(RINGS);
    if (!s_alive.exchange(true) && xTaskCreate(task, "chime", TASK_STACK, nullptr, 4, nullptr) != pdPASS) {
        s_alive.store(false);
        ESP_LOGE(TAG, "Create task failed");
    }
}

void stop()
{
    s_rings.store(0);
}

} // namespace esp_brookesia::apps::chime
