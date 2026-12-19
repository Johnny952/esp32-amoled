/*
 * Dirección del servidor de AIChats (la "OTA URL" de XiaoZhi), guardada en NVS.
 * Si no hay ninguna guardada se usa CONFIG_XIAOZHI_OTA_URL.
 */
#pragma once

#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AI_SERVER_URL_SIZE 128

/** Copia la dirección en uso; siempre deja una cadena válida. */
void ai_server_get_url(char *url, size_t size);

/** Guarda una dirección ya normalizada. No llamar desde una tarea con la pila en PSRAM. */
esp_err_t ai_server_set_url(const char *url);

/**
 * Completa lo que falte ("192.168.1.5:8180" -> "http://192.168.1.5:8180/api/ota/") y
 * asegura la barra final, que el servidor exige. ESP_ERR_INVALID_ARG si no es válida.
 */
esp_err_t ai_server_normalize_url(const char *input, char *url, size_t size);

/**
 * Comprueba el servidor y su puerto de voz sin registrar el dispositivo (solo GET).
 * Bloquea unos segundos. message recibe siempre un texto en español para el celular.
 */
esp_err_t ai_server_test(const char *url, char *message, size_t size);

#ifdef __cplusplus
}
#endif
