#include "wifi_portal.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <string>
#include <vector>

#include "ai_server.h"
#include "cJSON.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "system_status.hpp"

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

namespace wifi_portal {
namespace {

constexpr char TAG[] = "wifi_portal";
constexpr int64_t IDLE_TIMEOUT_US = 5LL * 60 * 1000000;
constexpr int64_t CONNECT_TIMEOUT_US = 25LL * 1000000;
constexpr int64_t LINGER_US = 20LL * 1000000;          // para leer el resultado o pasar al servidor
constexpr int64_t SERVER_LINGER_US = 120LL * 1000000;  // mientras se configura el servidor
constexpr int64_t LINK_TIMEOUT_US = 20LL * 1000000;
constexpr int MAX_ATTEMPTS = 3;
constexpr size_t MAX_BODY = 1024;
constexpr uint16_t MAX_APS = 20;

struct Network {
    std::string ssid;
    int rssi;
    bool open;
};

std::mutex s_mutex;                 // protege s_info, s_networks y s_request
Info s_info;
std::vector<Network> s_networks;
wifi_config_t s_request = {};

enum class ServerTest { IDLE, REQUESTED, LINKING, RUNNING, OK, FAILED };
std::atomic<ServerTest> s_server_test{ServerTest::IDLE};
char s_server_url[AI_SERVER_URL_SIZE] = {};   // la que se prueba; protegidos por s_mutex
char s_server_message[160] = {};

std::atomic<bool> s_alive{false};
std::atomic<bool> s_stop{false};
std::atomic<bool> s_connect_requested{false};
std::atomic<bool> s_scan_requested{false};
std::atomic<bool> s_scanning{false};
std::atomic<bool> s_scan_done{false};
std::atomic<bool> s_testing{false};
std::atomic<bool> s_got_ip{false};
std::atomic<int> s_disconnect_reason{0};
std::atomic<int> s_phones{0};
std::atomic<int64_t> s_last_activity{0};
std::atomic<int64_t> s_server_activity{0};
std::atomic<bool> s_link_up{false};   // conectado a la red de casa

void touch() { s_last_activity = esp_timer_get_time(); }

void set_state(State state, const char *error = "")
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_info.state = state;
    s_info.error = error;
}

State current_state()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_info.state;
}

const char *reason_text(int reason)
{
    switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
        return "No se encuentra la red";
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
        return "Clave incorrecta";
    default:
        return "No se pudo conectar";
    }
}

void on_event(void *, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT) {
        if (id == IP_EVENT_STA_GOT_IP) {
            s_link_up = true;
        }
        if (id == IP_EVENT_STA_GOT_IP && s_testing) {
            const auto *event = static_cast<ip_event_got_ip_t *>(data);
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                snprintf(s_info.ip, sizeof(s_info.ip), IPSTR, IP2STR(&event->ip_info.ip));
            }
            s_got_ip = true;
        }
        return;
    }
    switch (id) {
    case WIFI_EVENT_SCAN_DONE:
        s_scan_done = true;
        break;
    case WIFI_EVENT_AP_STACONNECTED:
        ++s_phones;
        touch();
        break;
    case WIFI_EVENT_AP_STADISCONNECTED:
        if (s_phones > 0) {
            --s_phones;
        }
        break;
    case WIFI_EVENT_STA_DISCONNECTED: {
        s_link_up = false;
        const auto *event = static_cast<wifi_event_sta_disconnected_t *>(data);
        // ASSOC_LEAVE es el eco de nuestro propio esp_wifi_disconnect().
        if (s_testing && event->reason != WIFI_REASON_ASSOC_LEAVE) {
            s_disconnect_reason = event->reason;
        }
        break;
    }
    default:
        break;
    }
}

// ------------------------------------------------------------------ HTTP

esp_err_t send_json(httpd_req_t *req, cJSON *root)
{
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (text == nullptr) {
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    const esp_err_t result = httpd_resp_sendstr(req, text);
    cJSON_free(text);
    return result;
}

esp_err_t index_handler(httpd_req_t *req)
{
    touch();
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, index_html_start, index_html_end - index_html_start);
}

esp_err_t networks_handler(httpd_req_t *req)
{
    touch();
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "scanning", s_scanning || s_scan_requested);
    cJSON *list = cJSON_AddArrayToObject(root, "networks");
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        for (const Network &network : s_networks) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "ssid", network.ssid.c_str());
            cJSON_AddNumberToObject(item, "rssi", network.rssi);
            cJSON_AddBoolToObject(item, "open", network.open);
            cJSON_AddItemToArray(list, item);
        }
    }
    return send_json(req, root);
}

esp_err_t rescan_handler(httpd_req_t *req)
{
    touch();
    s_scan_requested = true;
    httpd_resp_set_status(req, "202 Accepted");
    return httpd_resp_send(req, nullptr, 0);
}

esp_err_t status_handler(httpd_req_t *req)
{
    const Info info = get_info();
    const char *state = "waiting";
    if (info.state == State::CONNECTING || s_connect_requested) {
        state = "connecting";
    } else if (info.state == State::CONNECTED) {
        state = "connected";
    } else if (info.state == State::FAILED) {
        state = "failed";
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "state", state);
    cJSON_AddStringToObject(root, "ssid", info.sta_ssid);
    cJSON_AddStringToObject(root, "error", info.error);
    return send_json(req, root);
}

bool parse_credentials(const char *body, wifi_config_t &config)
{
    cJSON *root = cJSON_Parse(body);
    const cJSON *ssid = cJSON_GetObjectItem(root, "ssid");
    const cJSON *password = cJSON_GetObjectItem(root, "password");
    bool valid = cJSON_IsString(ssid) && cJSON_IsString(password);
    if (valid) {
        const size_t ssid_length = strlen(ssid->valuestring);
        const size_t password_length = strlen(password->valuestring);
        valid = ssid_length >= 1 && ssid_length <= sizeof(config.sta.ssid) &&
                (password_length == 0 ||
                 (password_length >= 8 && password_length <= sizeof(config.sta.password)));
        if (valid) {
            config = {};
            memcpy(config.sta.ssid, ssid->valuestring, ssid_length);
            memcpy(config.sta.password, password->valuestring, password_length);
            config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
            config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
            config.sta.pmf_cfg.capable = true;
            config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
        }
    }
    cJSON_Delete(root);
    return valid;
}

/** Lee el cuerpo completo. Si falla ya dejó enviada la respuesta de error que corresponda. */
bool read_body(httpd_req_t *req, std::string &body)
{
    if (req->content_len == 0 || req->content_len > MAX_BODY) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Solicitud no valida");
        return false;
    }
    body.assign(req->content_len, '\0');
    size_t received = 0;
    while (received < body.size()) {
        const int count = httpd_req_recv(req, &body[received], body.size() - received);
        if (count <= 0) {
            return false;
        }
        received += count;
    }
    return true;
}

void touch_server()
{
    touch();
    s_server_activity = esp_timer_get_time();
}

bool server_test_busy()
{
    const ServerTest test = s_server_test;
    return test == ServerTest::REQUESTED || test == ServerTest::LINKING || test == ServerTest::RUNNING;
}

void finish_server_test(bool ok, const char *message)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        snprintf(s_server_message, sizeof(s_server_message), "%s", message);
    }
    s_server_test = ok ? ServerTest::OK : ServerTest::FAILED;
}

esp_err_t server_get_handler(httpd_req_t *req)
{
    touch_server();
    char url[AI_SERVER_URL_SIZE];
    ai_server_get_url(url, sizeof(url));
    const ServerTest test = s_server_test;
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "url", url);
    cJSON_AddStringToObject(root, "test", server_test_busy() ? "running" :
                            test == ServerTest::OK ? "ok" : test == ServerTest::FAILED ? "failed" : "idle");
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        cJSON_AddStringToObject(root, "message", s_server_message);
    }
    return send_json(req, root);
}

/** Lee {"url": ...}, la normaliza y responde el error si no sirve. */
bool read_server_url(httpd_req_t *req, char (&url)[AI_SERVER_URL_SIZE])
{
    std::string body;
    if (!read_body(req, body)) {
        return false;
    }
    cJSON *root = cJSON_Parse(body.c_str());
    const cJSON *item = cJSON_GetObjectItem(root, "url");
    const bool valid = cJSON_IsString(item) &&
                       ai_server_normalize_url(item->valuestring, url, sizeof(url)) == ESP_OK;
    cJSON_Delete(root);
    if (!valid) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Direccion no valida");
    }
    return valid;
}

esp_err_t send_server_url(httpd_req_t *req, const char *url)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "url", url);
    return send_json(req, root);
}

esp_err_t server_save_handler(httpd_req_t *req)
{
    touch_server();
    char url[AI_SERVER_URL_SIZE];
    if (!read_server_url(req, url)) {
        return ESP_FAIL;
    }
    if (ai_server_set_url(url) != ESP_OK) {
        return httpd_resp_send_500(req);
    }
    return send_server_url(req, url);
}

esp_err_t server_test_handler(httpd_req_t *req)
{
    touch_server();
    char url[AI_SERVER_URL_SIZE];
    if (!read_server_url(req, url)) {
        return ESP_FAIL;
    }
    if (server_test_busy() || s_testing || s_connect_requested) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_send(req, nullptr, 0);
    }
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        memcpy(s_server_url, url, sizeof(s_server_url));
        s_server_message[0] = '\0';
    }
    s_server_test = ServerTest::REQUESTED;
    return send_server_url(req, url);
}

// Tarea aparte: la prueba bloquea varios segundos y el portal debe seguir respondiendo.
void server_test_task(void *)
{
    char url[AI_SERVER_URL_SIZE];
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        memcpy(url, s_server_url, sizeof(url));
    }
    char message[sizeof(s_server_message)];
    const bool ok = ai_server_test(url, message, sizeof(message)) == ESP_OK;
    touch_server();
    finish_server_test(ok, message);
    vTaskDelete(nullptr);
}

void launch_server_test()
{
    s_server_test = ServerTest::RUNNING;
    if (xTaskCreate(server_test_task, "server_test", 8192, nullptr, 4, nullptr) != pdPASS) {
        finish_server_test(false, "El dispositivo no tiene memoria libre para la prueba");
    }
}

esp_err_t connect_handler(httpd_req_t *req)
{
    touch();
    std::string body;
    if (!read_body(req, body)) {
        return ESP_FAIL;
    }

    wifi_config_t config = {};
    if (!parse_credentials(body.c_str(), config)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Red o clave no validas");
    }
    if (s_testing || s_connect_requested || server_test_busy() || current_state() == State::CONNECTED) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_send(req, nullptr, 0);
    }
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_request = config;
    }
    s_connect_requested = true;
    httpd_resp_set_status(req, "202 Accepted");
    return httpd_resp_send(req, nullptr, 0);
}

// Cualquier otra dirección lleva a la página: así el celular la abre solo.
esp_err_t redirect_handler(httpd_req_t *req, httpd_err_code_t)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_sendstr(req, "Configurar WiFi");
}

httpd_handle_t start_http()
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_open_sockets = 4;
    config.lru_purge_enable = true;
    config.max_uri_handlers = 10;
    config.stack_size = 5120;
    httpd_handle_t server = nullptr;
    if (httpd_start(&server, &config) != ESP_OK) {
        return nullptr;
    }
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_handler},
        {.uri = "/api/networks", .method = HTTP_GET, .handler = networks_handler},
        {.uri = "/api/status", .method = HTTP_GET, .handler = status_handler},
        {.uri = "/api/rescan", .method = HTTP_POST, .handler = rescan_handler},
        {.uri = "/api/connect", .method = HTTP_POST, .handler = connect_handler},
        {.uri = "/api/server", .method = HTTP_GET, .handler = server_get_handler},
        {.uri = "/api/server", .method = HTTP_POST, .handler = server_save_handler},
        {.uri = "/api/server/test", .method = HTTP_POST, .handler = server_test_handler},
    };
    for (const httpd_uri_t &route : routes) {
        httpd_register_uri_handler(server, &route);
    }
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, redirect_handler);
    return server;
}

// ------------------------------------------------------------------ DNS

int open_dns()
{
    const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        return -1;
    }
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(53);
    address.sin_addr.s_addr = inet_addr("192.168.4.1");
    const timeval timeout = {.tv_sec = 0, .tv_usec = 100000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    if (bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/** Espera hasta 100 ms una consulta y responde siempre con la dirección de la placa. */
void serve_dns(int fd)
{
    uint8_t packet[300];
    sockaddr_in client = {};
    socklen_t client_length = sizeof(client);
    const int length = recvfrom(fd, packet, sizeof(packet) - 16, 0,
                                reinterpret_cast<sockaddr *>(&client), &client_length);
    if (length < 17 || (packet[2] & 0x80) != 0 || packet[4] != 0 || packet[5] != 1) {
        return;
    }
    int end = 12;
    while (end < length && packet[end] != 0) {
        if (packet[end] > 63) {
            return;
        }
        end += packet[end] + 1;
    }
    end += 5;   // cero final, tipo y clase
    if (end > length) {
        return;
    }
    const bool is_a = packet[end - 4] == 0 && packet[end - 3] == 1;
    packet[2] = 0x84 | (packet[2] & 0x01);
    packet[3] = 0;
    packet[6] = 0;
    packet[7] = is_a ? 1 : 0;
    memset(packet + 8, 0, 4);
    if (is_a) {
        const uint8_t answer[16] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4, 192, 168, 4, 1};
        memcpy(packet + end, answer, sizeof(answer));
        end += sizeof(answer);
    }
    sendto(fd, packet, end, 0, reinterpret_cast<sockaddr *>(&client), client_length);
}

// ------------------------------------------------------------------ tarea

void collect_scan()
{
    uint16_t count = MAX_APS;
    std::vector<wifi_ap_record_t> records(count);
    std::vector<Network> networks;
    if (esp_wifi_scan_get_ap_records(&count, records.data()) == ESP_OK) {
        for (uint16_t i = 0; i < count; ++i) {   // ya vienen ordenadas por señal
            const char *raw = reinterpret_cast<const char *>(records[i].ssid);
            std::string ssid(raw, strnlen(raw, 32));
            const bool repeated = std::any_of(networks.begin(), networks.end(),
            [&ssid](const Network &network) {
                return network.ssid == ssid;
            });
            if (!ssid.empty() && !repeated) {
                networks.push_back({ssid, records[i].rssi, records[i].authmode == WIFI_AUTH_OPEN});
            }
        }
    }
    ESP_LOGI(TAG, "Busqueda terminada: %u redes", static_cast<unsigned>(networks.size()));
    std::lock_guard<std::mutex> lock(s_mutex);
    s_networks.swap(networks);
}

void start_scan()
{
    s_scan_done = false;
    s_scanning = esp_wifi_scan_start(nullptr, false) == ESP_OK;
}

void make_access_point(wifi_config_t &config)
{
    // Sin caracteres que se confundan al leerlos en la pantalla (0/o, 1/l/i).
    constexpr char ALPHABET[] = "abcdefghjkmnpqrstuvwxyz23456789";
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);

    std::lock_guard<std::mutex> lock(s_mutex);
    s_info = {};
    s_info.state = State::STARTING;
    snprintf(s_info.ap_ssid, sizeof(s_info.ap_ssid), "Yuni-%02X%02X", mac[4], mac[5]);
    for (int i = 0; i < 10; ++i) {
        s_info.ap_password[i] = ALPHABET[esp_random() % (sizeof(ALPHABET) - 1)];
    }

    config = {};
    config.ap.ssid_len = strlen(s_info.ap_ssid);
    memcpy(config.ap.ssid, s_info.ap_ssid, config.ap.ssid_len);
    memcpy(config.ap.password, s_info.ap_password, strlen(s_info.ap_password));
    config.ap.channel = 1;
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    config.ap.max_connection = 2;
    config.ap.beacon_interval = 100;
}

void begin_attempt()
{
    s_disconnect_reason = 0;
    if (esp_wifi_connect() != ESP_OK) {
        s_disconnect_reason = WIFI_REASON_UNSPECIFIED;
    }
}

void run()
{
    wifi_config_t previous = {};
    wifi_config_t access_point = {};
    make_access_point(access_point);

    if (esp_netif_get_handle_from_ifkey("WIFI_AP_DEF") == nullptr &&
            esp_netif_create_default_wifi_ap() == nullptr) {
        set_state(State::ERROR, "Memoria insuficiente");
        return;
    }
    esp_event_handler_instance_t wifi_events = nullptr;
    esp_event_handler_instance_t ip_events = nullptr;
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, nullptr, &wifi_events);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr, &ip_events);

    httpd_handle_t server = nullptr;
    int dns = -1;
    bool connected = false;
    const esp_err_t begin_result = brookesia::system_status::begin_wifi_provisioning(access_point);
    if (begin_result == ESP_OK) {
        esp_wifi_get_config(WIFI_IF_STA, &previous);
        server = start_http();
        dns = open_dns();
    }

    if (server == nullptr || dns < 0) {
        ESP_LOGE(TAG, "No se pudo abrir el portal: %s", esp_err_to_name(begin_result));
        set_state(State::ERROR, "No se pudo abrir la red temporal");
    } else {
        ESP_LOGI(TAG, "Portal abierto en la red %s", get_info().ap_ssid);
        set_state(State::WAITING_PHONE);
        touch();
        start_scan();

        int attempts = 0;
        int64_t deadline = 0;
        int64_t close_at = 0;
        int64_t link_deadline = 0;
        int64_t link_retry_at = 0;
        while (!s_stop) {
            serve_dns(dns);
            const int64_t now = esp_timer_get_time();

            if (s_scanning && s_scan_done) {
                collect_scan();
                s_scanning = false;
            }
            if (s_scan_requested && !s_scanning && !s_testing && !connected &&
                    s_server_test != ServerTest::LINKING) {
                s_scan_requested = false;
                start_scan();
            }

            // Al abrir el portal se suelta la red de casa: para probar el servidor hay que volver a ella.
            if (s_server_test == ServerTest::REQUESTED && !s_scanning) {
                if (s_link_up) {
                    launch_server_test();
                } else if (previous.sta.ssid[0] == '\0') {
                    finish_server_test(false, "Primero conecta el dispositivo a tu WiFi");
                } else {
                    s_server_test = ServerTest::LINKING;
                    link_deadline = now + LINK_TIMEOUT_US;
                    link_retry_at = 0;
                }
            } else if (s_server_test == ServerTest::LINKING) {
                if (s_link_up) {
                    launch_server_test();
                } else if (now > link_deadline) {
                    esp_wifi_disconnect();
                    finish_server_test(false, "El dispositivo no pudo volver a tu WiFi. Elige tu red primero");
                } else if (now > link_retry_at) {
                    link_retry_at = now + 3000000;
                    esp_wifi_connect();   // si ya está conectando devuelve un error sin efecto
                }
            }

            if (connected) {
                const int64_t server_activity = s_server_activity;
                if (now > close_at && !server_test_busy() &&
                        (server_activity == 0 || now > server_activity + SERVER_LINGER_US)) {
                    break;
                }
                continue;
            }

            if (s_testing) {
                if (s_got_ip) {
                    s_testing = false;
                    connected = true;
                    close_at = now + LINGER_US;
                    set_state(State::CONNECTED);
                    ESP_LOGI(TAG, "Conectado con las credenciales nuevas");
                } else if (s_disconnect_reason != 0 || now > deadline) {
                    const int reason = s_disconnect_reason;
                    if (now < deadline && attempts < MAX_ATTEMPTS) {
                        ++attempts;
                        begin_attempt();
                    } else {
                        s_testing = false;
                        esp_wifi_disconnect();
                        esp_wifi_set_config(WIFI_IF_STA, &previous);
                        ESP_LOGW(TAG, "No se pudo conectar (motivo %d)", reason);
                        set_state(State::FAILED, reason_text(reason));
                        touch();
                    }
                }
                continue;
            }

            if (s_connect_requested) {
                wifi_config_t request = {};
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    request = s_request;
                    s_request = {};
                    memset(s_info.sta_ssid, 0, sizeof(s_info.sta_ssid));
                    memcpy(s_info.sta_ssid, request.sta.ssid, sizeof(request.sta.ssid));
                    s_info.state = State::CONNECTING;
                    s_info.error = "";
                }
                if (s_scanning) {
                    esp_wifi_scan_stop();
                    s_scanning = false;
                }
                esp_wifi_disconnect();
                s_got_ip = false;
                s_disconnect_reason = 0;
                attempts = 1;
                deadline = now + CONNECT_TIMEOUT_US;
                s_testing = true;
                s_connect_requested = false;
                if (esp_wifi_set_config(WIFI_IF_STA, &request) == ESP_OK) {
                    begin_attempt();
                } else {
                    attempts = MAX_ATTEMPTS;
                    s_disconnect_reason = WIFI_REASON_UNSPECIFIED;
                }
                memset(&request, 0, sizeof(request));
                continue;
            }

            const State state = current_state();
            if (state == State::WAITING_PHONE && s_phones > 0) {
                set_state(State::PHONE_JOINED);
            } else if (state == State::PHONE_JOINED && s_phones == 0) {
                set_state(State::WAITING_PHONE);
            }
            if (now - s_last_activity > IDLE_TIMEOUT_US) {
                set_state(State::TIMED_OUT);
                break;
            }
        }

        // Cerrado a mitad de una prueba: se recupera la red anterior.
        if (s_testing) {
            s_testing = false;
            esp_wifi_disconnect();
            esp_wifi_set_config(WIFI_IF_STA, &previous);
        }
    }

    while (s_server_test == ServerTest::RUNNING) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (dns >= 0) {
        close(dns);
    }
    if (server != nullptr) {
        httpd_stop(server);
    }
    if (s_scanning) {
        esp_wifi_scan_stop();
        s_scanning = false;
    }
    if (begin_result == ESP_OK) {
        const esp_err_t result = brookesia::system_status::end_wifi_provisioning(connected);
        if (result != ESP_OK) {
            ESP_LOGW(TAG, "Al volver al modo normal: %s", esp_err_to_name(result));
        }
    }
    esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_events);
    esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_events);
    memset(&previous, 0, sizeof(previous));

    std::lock_guard<std::mutex> lock(s_mutex);
    s_networks.clear();
    s_request = {};
    memset(s_info.ap_password, 0, sizeof(s_info.ap_password));
    if (s_stop && !connected) {
        s_info.state = State::OFF;
    }
    ESP_LOGI(TAG, "Portal cerrado");
}

void task(void *)
{
    run();
    s_alive = false;
    vTaskDelete(nullptr);
}

} // namespace

esp_err_t start()
{
    if (s_alive.exchange(true)) {
        return ESP_ERR_INVALID_STATE;
    }
    s_stop = false;
    s_connect_requested = false;
    s_scan_requested = false;
    s_scanning = false;
    s_scan_done = false;
    s_testing = false;
    s_got_ip = false;
    s_disconnect_reason = 0;
    s_phones = 0;
    s_server_test = ServerTest::IDLE;
    s_server_activity = 0;
    s_link_up = false;
    set_state(State::STARTING);
    // Pila interna: esta tarea escribe en la flash (credenciales).
    if (xTaskCreate(task, "wifi_portal", 6144, nullptr, 4, nullptr) != pdPASS) {
        set_state(State::ERROR, "Memoria insuficiente");
        s_alive = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void stop()
{
    s_stop = true;
}

Info get_info()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_info;
}

} // namespace wifi_portal
