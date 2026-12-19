/*
 * Configuración del WiFi desde el celular: red temporal WPA2 + página web.
 * system_status sigue siendo el dueño del WiFi; aquí solo se usa su modo de configuración.
 */
#pragma once

#include "esp_err.h"

namespace wifi_portal {

enum class State {
    OFF,
    STARTING,
    WAITING_PHONE,   // red temporal visible, nadie unido
    PHONE_JOINED,    // el celular está en la red temporal
    CONNECTING,      // probando las credenciales
    CONNECTED,       // conectado; la red temporal se cierra sola a los pocos segundos
    FAILED,          // no se pudo conectar; la página permite reintentar
    TIMED_OUT,       // cerrado por inactividad
    ERROR,
};

struct Info {
    State state = State::OFF;
    char ap_ssid[33] = {};
    char ap_password[16] = {};
    char sta_ssid[33] = {};
    char ip[16] = {};
    const char *error = "";   // texto corto sin tildes (la fuente de la pantalla no las trae)
};

/** Abre el portal. ESP_ERR_INVALID_STATE si el anterior todavía se está cerrando o sigue abierto. */
esp_err_t start();

/** Pide cerrarlo. No bloquea: se puede llamar desde LVGL. */
void stop();

Info get_info();

} // namespace wifi_portal
