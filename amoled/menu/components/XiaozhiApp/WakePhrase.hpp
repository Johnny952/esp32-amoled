/* Frase de activación del usuario, guardada en NVS. No llamar desde tareas con la pila en PSRAM. */
#pragma once

#include "PhraseMatcher.hpp"
#include "esp_err.h"

namespace esp_brookesia::apps::wake_phrase {

constexpr int SENSITIVITY_LEVELS = 3;   // baja, media y alta

bool exists();
bool load(PhraseModel &model);
esp_err_t save(const PhraseModel &model);
esp_err_t erase();

int sensitivity();
esp_err_t set_sensitivity(int level);

/** Distancia máxima para aceptar la frase con la sensibilidad elegida. */
float threshold(const PhraseModel &model);

} // namespace esp_brookesia::apps::wake_phrase
