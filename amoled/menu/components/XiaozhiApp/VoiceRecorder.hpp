/*
 * Enseña y prueba la frase de activación con el mismo audio limpio (eco
 * cancelado, dos micrófonos combinados, 16 kHz) que escucha AIChats. El audio
 * no se guarda ni sale de la placa: solo se conservan los vectores aprendidos.
 */
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "PhraseMatcher.hpp"

namespace esp_brookesia::apps {

class XiaozhiAudioProcessor;

class VoiceRecorder {
public:
    enum class State : uint8_t {
        Off,
        Preparing,
        Waiting,     // esperando que hable
        Hearing,     // hablando ahora
        Saved,         // aceptada; pasa sola a la siguiente
        TooQuiet,      // rechazada; se vuelve a pedir
        TooLong,
        Unclear,
        Learned,       // frase aprendida y guardada
        NotDistinct,   // se parece demasiado a las otras
        Matched,       // en la prueba: era la frase
        NotMatched,
        Busy,          // otra app usa el micrófono
        Error,
    };

    struct Step {
        const char *prompt;
        bool phrase;          // falso si es un ejemplo de lo que no debe activarla
        int min_peak = 800;   // más bajo que esto se rechaza
    };

    static VoiceRecorder &instance();

    /** Pide los ejemplos uno a uno y aprende la frase. steps debe seguir existiendo hasta stop(). */
    bool startLearning(const Step *steps, size_t count);
    /** Escucha y dice si cada frase es la aprendida. */
    bool startTest();
    /** Espera a que se libere el micrófono. No llamar desde la tarea de grabación. */
    void stop();
    /** Descarta el último ejemplo aceptado y lo vuelve a pedir. */
    void undo() { _undo.store(true); }

    State state() const { return _state.load(); }
    size_t step() const { return _step.load(); }
    /** Nivel del micrófono, de 0 a 100. */
    int level() const { return _level.load(); }

private:
    bool start();
    void run();
    bool capture(XiaozhiAudioProcessor &processor);
    void onFrame(const int16_t *pcm, size_t samples);
    /** Devuelve cuánto dejar el resultado en pantalla antes de seguir, en ms. */
    uint32_t handlePhrase();
    bool learn();
    bool wait(uint32_t ms) const;

    const Step *_steps = nullptr;   // nulo durante la prueba
    size_t _count = 0;
    std::vector<PhraseFeatures> _examples;
    PhraseModel _model;
    float _threshold = 0;

    // Es de la tarea de audio mientras _collecting es verdadero, y de la de grabación si no.
    PhraseSegmenter _segmenter;
    bool _too_long = false;

    std::atomic<bool> _running{false};
    std::atomic<bool> _alive{false};
    std::atomic<bool> _collecting{false};
    std::atomic<bool> _complete{false};
    std::atomic<bool> _undo{false};
    std::atomic<State> _state{State::Off};
    std::atomic<size_t> _step{0};
    std::atomic<int> _level{0};
};

} // namespace esp_brookesia::apps
