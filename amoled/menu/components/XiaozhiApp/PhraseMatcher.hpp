/*
 * Reconoce una frase corta comparándola con ejemplos grabados por el usuario:
 * coeficientes cepstrales y alineación temporal dinámica (DTW), sin red neuronal.
 * No depende del ESP32: el mismo código se prueba en el PC.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace esp_brookesia::apps {

/** Una frase como secuencia de vectores de 10 ms. */
using PhraseFeatures = std::vector<int8_t>;

/** Corta el audio de 16 kHz en frases separadas por silencio. */
class PhraseSegmenter {
public:
    enum class Event : uint8_t { None, Complete, TooLong };

    PhraseSegmenter();
    void reset();
    /** Tras Complete, samples() contiene la frase hasta la siguiente llamada. */
    Event feed(const int16_t *pcm, size_t count);

    bool active() const { return _active; }
    int peak() const { return _peak; }
    const std::vector<int16_t> &samples() const { return _samples; }

private:
    Event block();

    std::vector<int16_t> _samples;
    size_t _block_fill = 0;
    size_t _loud = 0;
    size_t _quiet = 0;
    float _noise = 60;
    int _peak = 0;
    bool _active = false;
    bool _overflow = false;
    bool _done = false;
};

class PhraseModel {
public:
    /** Recorta el silencio y calcula los vectores. Falso si no dura lo que una frase corta. */
    static bool extract(const std::vector<int16_t> &pcm, PhraseFeatures &features);

    /** Aprende de los ejemplos. Falso si la frase no se distingue de las demás. */
    bool learn(const std::vector<PhraseFeatures> &phrases, const std::vector<PhraseFeatures> &others);

    /** Distancia a la frase aprendida: cuanto menor, más parecida. */
    float score(const PhraseFeatures &features) const;

    bool empty() const { return _templates.empty(); }
    float threshold() const { return _threshold; }

    std::vector<uint8_t> serialize() const;
    bool deserialize(const uint8_t *data, size_t size);

private:
    float score(const PhraseFeatures &features, size_t skip) const;

    std::vector<PhraseFeatures> _templates;
    float _threshold = 0;
};

} // namespace esp_brookesia::apps
