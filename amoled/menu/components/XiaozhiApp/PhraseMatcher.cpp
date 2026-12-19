#include "PhraseMatcher.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numeric>

namespace esp_brookesia::apps {

namespace {

constexpr float PI = 3.14159265f;
constexpr size_t RATE = 16000;
constexpr size_t BLOCK = RATE / 100;          // 10 ms
constexpr size_t WINDOW = RATE / 40;          // 25 ms
constexpr size_t FFT = 512;
constexpr size_t MELS = 26;
constexpr size_t CEPSTRA = 12;
constexpr size_t DIM = CEPSTRA * 2;           // coeficientes y su variación

constexpr size_t PREROLL_BLOCKS = 25;
constexpr size_t END_BLOCKS = 30;
constexpr size_t MAX_BLOCKS = 240;
constexpr size_t START_BLOCKS = 4;
constexpr float MIN_LEVEL = 60;

constexpr size_t MIN_FRAMES = 25;
constexpr size_t MAX_FRAMES = 150;
constexpr size_t MIN_TEMPLATES = 3;
constexpr size_t MAX_TEMPLATES = 12;
constexpr size_t NEAREST = 3;
constexpr float NO_MATCH = 9;

constexpr uint32_t MAGIC = 0x31534850;        // "PHS1"

struct Tables {
    std::array<float, WINDOW> window;
    std::array<float, FFT / 2> cosine;
    std::array<float, FFT / 2> sine;
    std::array<std::array<float, MELS>, CEPSTRA> dct;
    std::array<float, MELS + 2> bins;

    Tables()
    {
        for (size_t i = 0; i < WINDOW; ++i) {
            window[i] = 0.54f - 0.46f * std::cos(2 * PI * i / (WINDOW - 1));
        }
        for (size_t i = 0; i < FFT / 2; ++i) {
            cosine[i] = std::cos(2 * PI * i / FFT);
            sine[i] = -std::sin(2 * PI * i / FFT);
        }
        for (size_t k = 0; k < CEPSTRA; ++k) {
            for (size_t m = 0; m < MELS; ++m) {
                dct[k][m] = std::cos(PI / MELS * (m + 0.5f) * (k + 1));
            }
        }
        const auto mel = [](float hz) { return 2595 * std::log10(1 + hz / 700); };
        const float low = mel(100);
        const float high = mel(7000);
        for (size_t i = 0; i < bins.size(); ++i) {
            const float value = low + (high - low) * i / (bins.size() - 1);
            bins[i] = 700 * (std::pow(10.0f, value / 2595) - 1) / RATE * FFT;
        }
    }
};

const Tables &tables()
{
    static const Tables instance;
    return instance;
}

void fft(std::vector<float> &re, std::vector<float> &im)
{
    const Tables &table = tables();
    for (size_t i = 1, j = 0; i < FFT; ++i) {
        size_t bit = FFT >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (size_t size = 2; size <= FFT; size <<= 1) {
        const size_t half = size / 2;
        const size_t stride = FFT / size;
        for (size_t start = 0; start < FFT; start += size) {
            for (size_t k = 0; k < half; ++k) {
                const float wr = table.cosine[k * stride];
                const float wi = table.sine[k * stride];
                const size_t a = start + k;
                const size_t b = a + half;
                const float tr = re[b] * wr - im[b] * wi;
                const float ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }
}

float level(const int16_t *pcm)
{
    float energy = 0;
    for (size_t i = 0; i < BLOCK; ++i) {
        energy += static_cast<float>(pcm[i]) * pcm[i];
    }
    return std::sqrt(energy / BLOCK);
}

/** Tramo con voz, en muestras. Ignora ruidos sueltos separados más de 200 ms. */
std::pair<size_t, size_t> voiced_range(const std::vector<int16_t> &pcm)
{
    std::vector<float> levels(pcm.size() / BLOCK);
    for (size_t i = 0; i < levels.size(); ++i) {
        levels[i] = level(pcm.data() + i * BLOCK);
    }
    if (levels.empty()) {
        return {0, 0};
    }
    std::vector<float> sorted = levels;
    std::sort(sorted.begin(), sorted.end());
    const float noise = sorted[sorted.size() / 10];
    const float loud = sorted[(sorted.size() - 1) * 95 / 100];
    const float threshold = std::max({MIN_LEVEL, loud * 0.12f, noise * 1.8f});

    size_t best_first = 0, best_last = 0, first = 0, last = 0;
    float best = 0, sum = 0;
    bool open = false;
    for (size_t i = 0; i < levels.size(); ++i) {
        if (levels[i] <= threshold) {
            continue;
        }
        if (!open || i - last > 20) {
            first = i;
            sum = 0;
            open = true;
        }
        last = i;
        sum += levels[i];
        if (sum > best) {
            best = sum;
            best_first = first;
            best_last = last;
        }
    }
    if (best == 0) {
        return {0, 0};
    }
    return {
        (best_first > 3 ? best_first - 3 : 0) * BLOCK,
        std::min(best_last + 5, levels.size()) * BLOCK,
    };
}

float deviation(const std::vector<float> &values)
{
    const float mean = std::accumulate(values.begin(), values.end(), 0.0f) / values.size();
    float sum = 0;
    for (float value : values) {
        sum += (value - mean) * (value - mean);
    }
    return std::sqrt(sum / values.size()) + 1e-6f;
}

float distance(const PhraseFeatures &a, const PhraseFeatures &b)
{
    const size_t rows = a.size() / DIM;
    const size_t columns = b.size() / DIM;
    if (rows == 0 || columns == 0 || rows * 10 > columns * 18 || columns * 10 > rows * 18) {
        return NO_MATCH;
    }
    constexpr float INFINITE = 1e9f;
    std::vector<float> previous(columns + 1, INFINITE);
    std::vector<float> current(columns + 1);
    previous[0] = 0;
    for (size_t i = 0; i < rows; ++i) {
        current[0] = INFINITE;
        const int8_t *x = &a[i * DIM];
        for (size_t j = 0; j < columns; ++j) {
            const int8_t *y = &b[j * DIM];
            int32_t dot = 0;
            for (size_t k = 0; k < DIM; ++k) {
                dot += x[k] * y[k];
            }
            const float cost = 1.0f - dot * (1.0f / (127.0f * 127.0f));
            current[j + 1] = std::min({previous[j] + 2 * cost, previous[j + 1] + cost, current[j] + cost});
        }
        std::swap(previous, current);
    }
    return previous[columns] / (rows + columns);
}

} // namespace

PhraseSegmenter::PhraseSegmenter()
{
    _samples.reserve(MAX_BLOCKS * BLOCK);
}

void PhraseSegmenter::reset()
{
    _samples.clear();
    _block_fill = 0;
    _loud = 0;
    _quiet = 0;
    _peak = 0;
    _active = false;
    _overflow = false;
    _done = false;
}

PhraseSegmenter::Event PhraseSegmenter::feed(const int16_t *pcm, size_t count)
{
    if (_done) {
        reset();
    }
    while (count > 0) {
        const size_t part = std::min(count, BLOCK - _block_fill);
        _samples.insert(_samples.end(), pcm, pcm + part);
        _block_fill += part;
        pcm += part;
        count -= part;
        if (_block_fill == BLOCK) {
            _block_fill = 0;
            const Event event = block();
            if (event != Event::None) {
                return event;   // el resto del fragmento es silencio
            }
        }
    }
    return Event::None;
}

PhraseSegmenter::Event PhraseSegmenter::block()
{
    const int16_t *pcm = _samples.data() + _samples.size() - BLOCK;
    const float now = level(pcm);
    // El ruido de fondo baja enseguida y sube despacio, para no seguir a la voz.
    _noise = now < _noise ? _noise + (now - _noise) * 0.2f : _noise * 1.002f;
    const bool loud = now > std::max(MIN_LEVEL, _noise * (_active ? 2.0f : 3.0f));

    if (_active) {
        for (size_t i = 0; i < BLOCK; ++i) {
            _peak = std::max(_peak, std::abs(static_cast<int>(pcm[i])));
        }
        _quiet = loud ? 0 : _quiet + 1;
        if (_quiet >= END_BLOCKS) {
            _done = true;
            _active = false;
            return _overflow ? Event::TooLong : Event::Complete;
        }
        if (_samples.size() >= MAX_BLOCKS * BLOCK) {
            _overflow = true;   // sigue hasta el silencio, sin acumular más audio
            _samples.clear();
        }
        return Event::None;
    }

    _loud = loud ? _loud + 1 : 0;
    if (_loud >= START_BLOCKS) {
        _active = true;
        _quiet = 0;
        _peak = 0;
        for (int16_t sample : _samples) {
            _peak = std::max(_peak, std::abs(static_cast<int>(sample)));
        }
    } else if (_samples.size() > PREROLL_BLOCKS * BLOCK) {
        _samples.erase(_samples.begin(), _samples.begin() + BLOCK);
    }
    return Event::None;
}

bool PhraseModel::extract(const std::vector<int16_t> &pcm, PhraseFeatures &features)
{
    const auto [begin, end] = voiced_range(pcm);
    if (end < begin + WINDOW) {
        return false;
    }
    const size_t frames = (end - begin - WINDOW) / BLOCK + 1;
    if (frames < MIN_FRAMES || frames > MAX_FRAMES) {
        return false;
    }

    const Tables &table = tables();
    std::vector<float> re(FFT), im(FFT), cepstra(frames * CEPSTRA), delta(frames * CEPSTRA);
    for (size_t frame = 0; frame < frames; ++frame) {
        const int16_t *samples = pcm.data() + begin + frame * BLOCK;
        std::fill(re.begin(), re.end(), 0.0f);
        std::fill(im.begin(), im.end(), 0.0f);
        for (size_t i = 0; i < WINDOW; ++i) {
            const float before = i > 0 || frame > 0 ? samples[static_cast<ptrdiff_t>(i) - 1] : 0;
            re[i] = (samples[i] - 0.97f * before) * table.window[i];
        }
        fft(re, im);
        std::array<float, MELS> mel;
        for (size_t m = 0; m < MELS; ++m) {
            const float left = table.bins[m], center = table.bins[m + 1], right = table.bins[m + 2];
            float sum = 0;
            for (size_t k = static_cast<size_t>(std::ceil(left)); k <= FFT / 2 && k < right; ++k) {
                const float weight = k < center ? (k - left) / (center - left) : (right - k) / (right - center);
                sum += weight * (re[k] * re[k] + im[k] * im[k]);
            }
            mel[m] = std::log(sum + 100);
        }
        for (size_t c = 0; c < CEPSTRA; ++c) {
            float sum = 0;
            for (size_t m = 0; m < MELS; ++m) {
                sum += table.dct[c][m] * mel[m];
            }
            cepstra[frame * CEPSTRA + c] = sum;
        }
    }

    // Quitar la media de cada coeficiente compensa el volumen y la distancia.
    for (size_t c = 0; c < CEPSTRA; ++c) {
        float mean = 0;
        for (size_t frame = 0; frame < frames; ++frame) {
            mean += cepstra[frame * CEPSTRA + c];
        }
        mean /= frames;
        for (size_t frame = 0; frame < frames; ++frame) {
            cepstra[frame * CEPSTRA + c] -= mean;
        }
    }
    for (size_t frame = 0; frame < frames; ++frame) {
        const size_t before = frame > 0 ? frame - 1 : 0;
        const size_t after = std::min(frame + 1, frames - 1);
        for (size_t c = 0; c < CEPSTRA; ++c) {
            delta[frame * CEPSTRA + c] =
                (cepstra[after * CEPSTRA + c] - cepstra[before * CEPSTRA + c]) / (after - before);
        }
    }

    const float cepstra_scale = 1 / deviation(cepstra);
    const float delta_scale = 0.7f / deviation(delta);
    features.resize(frames * DIM);
    for (size_t frame = 0; frame < frames; ++frame) {
        std::array<float, DIM> vector;
        float norm = 1e-9f;
        for (size_t c = 0; c < CEPSTRA; ++c) {
            vector[c] = cepstra[frame * CEPSTRA + c] * cepstra_scale;
            vector[CEPSTRA + c] = delta[frame * CEPSTRA + c] * delta_scale;
            norm += vector[c] * vector[c] + vector[CEPSTRA + c] * vector[CEPSTRA + c];
        }
        const float scale = 127 / std::sqrt(norm);
        for (size_t k = 0; k < DIM; ++k) {
            features[frame * DIM + k] = static_cast<int8_t>(std::lround(vector[k] * scale));
        }
    }
    return true;
}

float PhraseModel::score(const PhraseFeatures &features, size_t skip) const
{
    std::vector<float> distances;
    for (size_t i = 0; i < _templates.size(); ++i) {
        if (i != skip) {
            distances.push_back(distance(features, _templates[i]));
        }
    }
    if (distances.size() < 2) {
        return NO_MATCH;
    }
    const size_t count = std::min(NEAREST, distances.size());
    std::partial_sort(distances.begin(), distances.begin() + count, distances.end());
    return std::accumulate(distances.begin(), distances.begin() + count, 0.0f) / count;
}

float PhraseModel::score(const PhraseFeatures &features) const
{
    return score(features, _templates.size());
}

bool PhraseModel::learn(const std::vector<PhraseFeatures> &phrases, const std::vector<PhraseFeatures> &others)
{
    _templates = phrases;
    _threshold = 0;
    if (_templates.size() < MIN_TEMPLATES || _templates.size() > MAX_TEMPLATES) {
        _templates.clear();
        return false;
    }
    // Cada ejemplo se mide contra el resto, como si fuera una frase nueva.
    float worst = 0;
    for (size_t i = 0; i < _templates.size(); ++i) {
        worst = std::max(worst, score(_templates[i], i));
    }
    float nearest = NO_MATCH;
    for (const PhraseFeatures &other : others) {
        nearest = std::min(nearest, score(other));
    }
    if (nearest < worst * 1.08f) {
        _templates.clear();
        return false;
    }
    _threshold = std::min((worst + nearest) / 2, worst * 1.35f);
    return true;
}

std::vector<uint8_t> PhraseModel::serialize() const
{
    std::vector<uint8_t> data;
    const auto append = [&data](const void *source, size_t size) {
        const auto *bytes = static_cast<const uint8_t *>(source);
        data.insert(data.end(), bytes, bytes + size);
    };
    const uint16_t count = static_cast<uint16_t>(_templates.size());
    append(&MAGIC, sizeof(MAGIC));
    append(&_threshold, sizeof(_threshold));
    append(&count, sizeof(count));
    for (const PhraseFeatures &item : _templates) {
        const uint16_t frames = static_cast<uint16_t>(item.size() / DIM);
        append(&frames, sizeof(frames));
        append(item.data(), item.size());
    }
    return data;
}

bool PhraseModel::deserialize(const uint8_t *data, size_t size)
{
    _templates.clear();
    _threshold = 0;
    size_t at = 0;
    const auto take = [&](void *target, size_t length) {
        if (size - at < length) {
            return false;
        }
        memcpy(target, data + at, length);
        at += length;
        return true;
    };
    uint32_t magic = 0;
    float threshold = 0;
    uint16_t count = 0;
    if (!take(&magic, sizeof(magic)) || magic != MAGIC || !take(&threshold, sizeof(threshold)) ||
            !take(&count, sizeof(count)) || count < MIN_TEMPLATES || count > MAX_TEMPLATES ||
            !(threshold > 0 && threshold < 1)) {
        return false;
    }
    std::vector<PhraseFeatures> templates(count);
    for (PhraseFeatures &item : templates) {
        uint16_t frames = 0;
        if (!take(&frames, sizeof(frames)) || frames < MIN_FRAMES || frames > MAX_FRAMES) {
            return false;
        }
        item.resize(frames * DIM);
        if (!take(item.data(), item.size())) {
            return false;
        }
    }
    _templates = std::move(templates);
    _threshold = threshold;
    return true;
}

} // namespace esp_brookesia::apps
