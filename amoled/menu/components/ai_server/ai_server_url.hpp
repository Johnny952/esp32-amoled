// Análisis de direcciones, sin dependencias de ESP-IDF para poder probarlo en el PC.
#pragma once

#include <string>

namespace ai_server {

struct Endpoint {
    std::string host;
    int port = 0;
};

/** Separa host y puerto de una URL http, https, ws o wss. */
bool parse_endpoint(const std::string &url, Endpoint &endpoint);

/** Devuelve la URL completa con barra final, o vacío si no es válida. */
std::string normalize(const std::string &input, size_t max_length);

/** Busca la primera dirección ws:// o wss:// dentro de un texto. */
std::string find_websocket(const std::string &text);

} // namespace ai_server
