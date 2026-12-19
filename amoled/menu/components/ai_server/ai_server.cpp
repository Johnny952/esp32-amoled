#include "ai_server.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>

#include "ai_server_url.hpp"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "fcntl.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "sdkconfig.h"

namespace {

constexpr char TAG[] = "ai_server";
constexpr char NVS_NAMESPACE[] = "ai_server";
constexpr char NVS_KEY[] = "url";
constexpr int HTTP_TIMEOUT_MS = 5000;
constexpr int CONNECT_TIMEOUT_S = 4;
constexpr size_t MAX_RESPONSE = 1024;

bool port_is_open(const ai_server::Endpoint &endpoint)
{
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *address = nullptr;
    const std::string port = std::to_string(endpoint.port);
    if (getaddrinfo(endpoint.host.c_str(), port.c_str(), &hints, &address) != 0 || address == nullptr) {
        return false;
    }
    bool open = false;
    const int fd = socket(address->ai_family, address->ai_socktype, 0);
    if (fd >= 0) {
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
        if (connect(fd, address->ai_addr, address->ai_addrlen) == 0) {
            open = true;
        } else if (errno == EINPROGRESS) {
            fd_set writable;
            FD_ZERO(&writable);
            FD_SET(fd, &writable);
            timeval timeout = {.tv_sec = CONNECT_TIMEOUT_S, .tv_usec = 0};
            int error = 0;
            socklen_t length = sizeof(error);
            open = select(fd + 1, nullptr, &writable, nullptr, &timeout) == 1 &&
                   getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) == 0 && error == 0;
        }
        close(fd);
    }
    freeaddrinfo(address);
    return open;
}

/** Lee la respuesta GET del servidor. status queda en 0 si no hubo conexión. */
std::string http_get(const char *url, int &status)
{
    status = 0;
    esp_http_client_config_t config = {};
    config.url = url;
    config.timeout_ms = HTTP_TIMEOUT_MS;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        return "";
    }
    std::string body;
    if (esp_http_client_open(client, 0) == ESP_OK && esp_http_client_fetch_headers(client) >= 0) {
        status = esp_http_client_get_status_code(client);
        body.resize(MAX_RESPONSE);
        const int length = esp_http_client_read_response(client, body.data(), body.size());
        body.resize(length > 0 ? length : 0);
    }
    esp_http_client_cleanup(client);
    return body;
}

} // namespace

void ai_server_get_url(char *url, size_t size)
{
    if (url == nullptr || size == 0) {
        return;
    }
    nvs_handle_t handle = 0;
    size_t length = size;
    esp_err_t result = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (result == ESP_OK) {
        result = nvs_get_str(handle, NVS_KEY, url, &length);
        nvs_close(handle);
    }
    if (result != ESP_OK || url[0] == '\0') {
        snprintf(url, size, "%s", CONFIG_XIAOZHI_OTA_URL);
    }
}

esp_err_t ai_server_set_url(const char *url)
{
    char normalized[AI_SERVER_URL_SIZE];
    esp_err_t result = ai_server_normalize_url(url, normalized, sizeof(normalized));
    if (result != ESP_OK) {
        return result;
    }
    nvs_handle_t handle = 0;
    result = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (result != ESP_OK) {
        return result;
    }
    result = nvs_set_str(handle, NVS_KEY, normalized);
    if (result == ESP_OK) {
        result = nvs_commit(handle);
    }
    nvs_close(handle);
    ESP_LOGI(TAG, "Servidor guardado: %s (%s)", normalized, esp_err_to_name(result));
    return result;
}

esp_err_t ai_server_normalize_url(const char *input, char *url, size_t size)
{
    if (input == nullptr || url == nullptr || size == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    const std::string normalized = ai_server::normalize(input, size - 1);
    if (normalized.empty()) {
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(url, normalized.c_str(), normalized.size() + 1);
    return ESP_OK;
}

esp_err_t ai_server_test(const char *url, char *message, size_t size)
{
    ai_server::Endpoint server;
    if (!ai_server::parse_endpoint(url, server)) {
        snprintf(message, size, "La dirección no es válida");
        return ESP_ERR_INVALID_ARG;
    }
    int status = 0;
    const std::string body = http_get(url, status);
    ESP_LOGI(TAG, "Prueba de %s: HTTP %d", url, status);
    if (status == 0) {
        snprintf(message, size,
                 "No responde %s en el puerto %d. Revisa la dirección y que el servidor esté encendido",
                 server.host.c_str(), server.port);
        return ESP_ERR_NOT_FOUND;
    }
    if (status != 200) {
        snprintf(message, size, "El servidor responde con el error %d. Revisa el final de la dirección", status);
        return ESP_ERR_INVALID_RESPONSE;
    }

    ai_server::Endpoint voice;
    if (!ai_server::parse_endpoint(ai_server::find_websocket(body), voice)) {
        snprintf(message, size, "El servidor responde, pero no informó su dirección de voz. Pruébalo en AIChats");
        return ESP_OK;
    }
    if (!port_is_open(voice)) {
        ESP_LOGW(TAG, "Puerto de voz cerrado: %s:%d", voice.host.c_str(), voice.port);
        snprintf(message, size, "El servidor responde, pero no su puerto de voz (%s:%d)",
                 voice.host.c_str(), voice.port);
        return ESP_ERR_NOT_FOUND;
    }
    snprintf(message, size, "El servidor y la voz responden bien");
    return ESP_OK;
}
