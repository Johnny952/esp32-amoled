#include "VoiceRecorder.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <new>

#include "WakePhrase.hpp"
#include "XiaozhiAudioProcessor.hpp"
#include "bsp_board_extra.h"
#include "esp_ae_rate_cvt.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace esp_brookesia::apps {

namespace {

constexpr char TAG[] = "VoiceRecorder";
constexpr uint32_t DEVICE_RATE = CODEC_VOICE_SAMPLE_RATE;
constexpr uint32_t VOICE_RATE = XiaozhiAudioProcessor::SAMPLE_RATE;
constexpr size_t CHANNELS = XiaozhiAudioProcessor::INPUT_CHANNELS;
constexpr size_t TDM_SLOTS = CODEC_VOICE_INPUT_CHANNELS;
constexpr size_t TDM_SLOT[CHANNELS] = {0, 2, 1};   // micrófono 1, micrófono 2 y eco
constexpr size_t READ_FRAMES = DEVICE_RATE / 100;

struct CapsDeleter {
    void operator()(void *memory) const { heap_caps_free(memory); }
};
using Samples = std::unique_ptr<int16_t[], CapsDeleter>;

Samples allocate(size_t count, uint32_t caps)
{
    return Samples(static_cast<int16_t *>(heap_caps_malloc(count * sizeof(int16_t), caps)));
}

/** Reserva el micrófono y lo libera al salir. */
class Microphone {
public:
    esp_err_t open()
    {
        esp_err_t ret = bsp_extra_audio_session_acquire(BSP_EXTRA_AUDIO_OWNER_RECORDER);
        if (ret != ESP_OK) {
            return ESP_ERR_INVALID_STATE;
        }
        _acquired = true;
        ret = bsp_extra_codec_set_voice_fs(
            DEVICE_RATE, 16, TDM_SLOTS, BSP_EXTRA_ES7210_TDM_ALL_SLOTS_MASK,
            BSP_EXTRA_ES7210_PHYSICAL_CONNECTED_MIC_MASK
        );
        return ret == ESP_OK ? ESP_OK : ESP_FAIL;
    }

    ~Microphone()
    {
        if (_acquired) {
            (void)bsp_extra_codec_dev_stop();
            (void)bsp_extra_audio_session_release(BSP_EXTRA_AUDIO_OWNER_RECORDER);
        }
    }

private:
    bool _acquired = false;
};

/** Pasa los tres canales de 24 a 16 kHz. */
class Resamplers {
public:
    bool open()
    {
        esp_ae_rate_cvt_cfg_t config = {};
        config.src_rate = DEVICE_RATE;
        config.dest_rate = VOICE_RATE;
        config.channel = 1;
        config.bits_per_sample = 16;
        config.complexity = 2;
        config.perf_type = ESP_AE_RATE_CVT_PERF_TYPE_SPEED;
        for (auto &handle : _handles) {
            if (esp_ae_rate_cvt_open(&config, &handle) != ESP_AE_ERR_OK || !handle ||
                    esp_ae_rate_cvt_get_max_out_sample_num(handle, READ_FRAMES, &_max) != ESP_AE_ERR_OK) {
                return false;
            }
        }
        _out = allocate(_max, MALLOC_CAP_INTERNAL);
        return _max > 0 && _out;
    }

    ~Resamplers()
    {
        for (auto handle : _handles) {
            if (handle) {
                esp_ae_rate_cvt_close(handle);
            }
        }
    }

    size_t capacity() const { return _max; }

    /** Devuelve las muestras por canal escritas, intercaladas, en output. */
    size_t convert(const int16_t *tdm, size_t frames, int16_t *mono, int16_t *output)
    {
        size_t produced = 0;
        for (size_t channel = 0; channel < CHANNELS; ++channel) {
            for (size_t i = 0; i < frames; ++i) {
                mono[i] = tdm[i * TDM_SLOTS + TDM_SLOT[channel]];
            }
            uint32_t count = _max;
            if (esp_ae_rate_cvt_process(_handles[channel], mono, frames, _out.get(), &count) != ESP_AE_ERR_OK ||
                    (channel > 0 && count != produced)) {
                return 0;
            }
            produced = count;
            for (size_t i = 0; i < produced; ++i) {
                output[i * CHANNELS + channel] = _out[i];
            }
        }
        return produced;
    }

private:
    esp_ae_rate_cvt_handle_t _handles[CHANNELS] = {};
    uint32_t _max = 0;
    Samples _out;
};

} // namespace

VoiceRecorder &VoiceRecorder::instance()
{
    static VoiceRecorder recorder;
    return recorder;
}

bool VoiceRecorder::startLearning(const Step *steps, size_t count)
{
    stop();
    if (!steps || count == 0) {
        return false;
    }
    _steps = steps;
    _count = count;
    return start();
}

bool VoiceRecorder::startTest()
{
    stop();
    _steps = nullptr;
    _count = 0;
    if (!wake_phrase::load(_model)) {
        _state.store(State::Error);
        return false;
    }
    _threshold = wake_phrase::threshold(_model);
    return start();
}

bool VoiceRecorder::start()
{
    _examples.clear();
    _step.store(0);
    _level.store(0);
    _undo.store(false);
    _collecting.store(false);
    _state.store(State::Preparing);
    _running.store(true);
    _alive.store(true);
    // Pila en RAM interna: cargar el modelo de voz detiene la caché.
    if (xTaskCreatePinnedToCore([](void *arg) {
        auto *self = static_cast<VoiceRecorder *>(arg);
        self->run();
        self->_alive.store(false);
        vTaskDelete(nullptr);
    }, "voice_rec", 6 * 1024, this, 6, nullptr, 0) != pdPASS) {
        _running.store(false);
        _alive.store(false);
        _state.store(State::Error);
        return false;
    }
    return true;
}

void VoiceRecorder::stop()
{
    _running.store(false);
    while (_alive.load()) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    _state.store(State::Off);
}

bool VoiceRecorder::wait(uint32_t ms) const
{
    for (uint32_t elapsed = 0; elapsed < ms && _running.load(); elapsed += 20) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return _running.load();
}

void VoiceRecorder::run()
{
    // AIChats puede tardar un momento en soltar el micrófono al cerrarse.
    esp_err_t ret = ESP_ERR_INVALID_STATE;
    for (int attempt = 0; attempt < 15 && _running.load(); ++attempt) {
        Microphone microphone;
        ret = microphone.open();
        if (ret == ESP_ERR_INVALID_STATE) {
            wait(200);
            continue;
        }
        if (ret != ESP_OK) {
            break;
        }

        std::unique_ptr<XiaozhiAudioProcessor> processor(new (std::nothrow) XiaozhiAudioProcessor());
        if (!processor || !processor->initialize()) {
            ret = ESP_FAIL;
            break;
        }
        processor->setPcmFrameCallback([this](const int16_t *samples, size_t count) { onFrame(samples, count); });
        ret = processor->enableVoiceProcessing(true) && capture(*processor) ? ESP_OK : ESP_FAIL;
        _collecting.store(false);
        processor->shutdown();
        break;
    }
    _level.store(0);
    _examples.clear();
    if (ret != ESP_OK && _running.load()) {
        ESP_LOGE(TAG, "Recording failed: %s", esp_err_to_name(ret));
        _state.store(ret == ESP_ERR_INVALID_STATE ? State::Busy : State::Error);
    }
}

bool VoiceRecorder::capture(XiaozhiAudioProcessor &processor)
{
    Resamplers resamplers;
    if (!resamplers.open()) {
        return false;
    }
    Samples tdm = allocate(READ_FRAMES * TDM_SLOTS, MALLOC_CAP_INTERNAL);
    Samples mono = allocate(READ_FRAMES, MALLOC_CAP_INTERNAL);
    Samples input = allocate(resamplers.capacity() * CHANNELS, MALLOC_CAP_INTERNAL);
    if (!tdm || !mono || !input) {
        return false;
    }

    int failures = 0;
    uint32_t pause_until = xTaskGetTickCount() + pdMS_TO_TICKS(500);   // deja estabilizar el micrófono
    bool paused = true;
    while (_running.load()) {
        size_t bytes = 0;
        if (bsp_extra_i2s_read(tdm.get(), READ_FRAMES * TDM_SLOTS * sizeof(int16_t), &bytes, 100) != ESP_OK ||
                bytes == 0) {
            if (++failures > 50) {
                return false;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        failures = 0;
        const size_t frames = resamplers.convert(
            tdm.get(), bytes / (TDM_SLOTS * sizeof(int16_t)), mono.get(), input.get()
        );
        if (frames > 0) {
            processor.feed(input.get(), frames);
        }

        if (_undo.exchange(false) && !_examples.empty() && !_complete.load()) {
            _collecting.store(false);
            _examples.pop_back();
            _step.store(_examples.size());
            _complete.store(false);
            pause_until = xTaskGetTickCount() + pdMS_TO_TICKS(600);
            paused = true;
        } else if (_complete.load()) {
            pause_until = xTaskGetTickCount() + pdMS_TO_TICKS(handlePhrase());
            paused = true;
        } else if (paused && static_cast<int32_t>(xTaskGetTickCount() - pause_until) >= 0) {
            paused = false;
            if (_steps && _step.load() >= _count) {
                _state.store(learn() ? State::Learned : State::NotDistinct);
                return true;
            }
            _segmenter.reset();
            _complete.store(false);
            _state.store(State::Waiting);
            _collecting.store(true);
        }
    }
    return true;
}

/** Llega desde la tarea de audio: 60 ms de voz limpia. */
void VoiceRecorder::onFrame(const int16_t *pcm, size_t samples)
{
    int peak = 0;
    for (size_t i = 0; i < samples; ++i) {
        peak = std::max(peak, std::abs(static_cast<int>(pcm[i])));
    }
    _level.store(std::min(100, peak * 100 / 4000));
    if (!_collecting.load()) {
        return;
    }
    const PhraseSegmenter::Event event = _segmenter.feed(pcm, samples);
    if (event != PhraseSegmenter::Event::None) {
        _too_long = event == PhraseSegmenter::Event::TooLong;
        _complete.store(true);
        _collecting.store(false);
    } else {
        _state.store(_segmenter.active() ? State::Hearing : State::Waiting);
    }
}

uint32_t VoiceRecorder::handlePhrase()
{
    constexpr uint32_t ACCEPTED_MS = 900;
    constexpr uint32_t REJECTED_MS = 1800;
    constexpr uint32_t LAST_MS = 3000;   // da tiempo a repetir el último

    _complete.store(false);
    const int64_t begin = esp_timer_get_time();
    PhraseFeatures features;
    const bool clear = !_too_long && PhraseModel::extract(_segmenter.samples(), features);
    if (!_steps) {
        const float score = clear ? _model.score(features) : 0;
        const bool matched = clear && score < _threshold;
        ESP_LOGI(TAG, "test: %s score=%.3f threshold=%.3f peak=%d %d ms", matched ? "match" : "no match", score,
                 _threshold, _segmenter.peak(), static_cast<int>((esp_timer_get_time() - begin) / 1000));
        _state.store(matched ? State::Matched : State::NotMatched);
        return 1300;
    }

    const size_t index = _step.load();
    State result = State::Saved;
    if (_too_long) {
        result = State::TooLong;
    } else if (_segmenter.peak() < _steps[index].min_peak) {
        result = State::TooQuiet;
    } else if (!clear) {
        result = State::Unclear;
    } else {
        _examples.push_back(std::move(features));
        _step.store(index + 1);
    }
    ESP_LOGI(TAG, "step=%u peak=%d result=%d", static_cast<unsigned>(index), _segmenter.peak(),
             static_cast<int>(result));
    _state.store(result);
    return result != State::Saved ? REJECTED_MS : _step.load() < _count ? ACCEPTED_MS : LAST_MS;
}

bool VoiceRecorder::learn()
{
    std::vector<PhraseFeatures> phrases;
    std::vector<PhraseFeatures> others;
    for (size_t i = 0; i < _examples.size(); ++i) {
        (_steps[i].phrase ? phrases : others).push_back(std::move(_examples[i]));
    }
    _examples.clear();
    if (!_model.learn(phrases, others)) {
        ESP_LOGW(TAG, "The phrase is too close to the others");
        return false;
    }
    const esp_err_t ret = wake_phrase::save(_model);
    ESP_LOGI(TAG, "learned: threshold=%.3f save=%s", _model.threshold(), esp_err_to_name(ret));
    return ret == ESP_OK;
}

} // namespace esp_brookesia::apps
