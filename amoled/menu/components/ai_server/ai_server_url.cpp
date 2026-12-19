#include "ai_server_url.hpp"

#include <cstring>

namespace ai_server {

bool parse_endpoint(const std::string &url, Endpoint &endpoint)
{
    const size_t separator = url.find("://");
    if (separator == std::string::npos) {
        return false;
    }
    const std::string scheme = url.substr(0, separator);
    int port = 0;
    if (scheme == "http" || scheme == "ws") {
        port = 80;
    } else if (scheme == "https" || scheme == "wss") {
        port = 443;
    } else {
        return false;
    }

    const size_t start = separator + 3;
    const size_t end = url.find_first_of("/?#", start);
    std::string host = url.substr(start, end == std::string::npos ? end : end - start);
    const size_t colon = host.find(':');
    if (colon != std::string::npos) {
        const std::string digits = host.substr(colon + 1);
        if (digits.empty() || digits.size() > 5 ||
                digits.find_first_not_of("0123456789") != std::string::npos) {
            return false;
        }
        port = std::stoi(digits);
        host.resize(colon);
    }
    if (host.empty() || port < 1 || port > 65535 ||
            host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_") !=
            std::string::npos) {
        return false;
    }
    endpoint.host = host;
    endpoint.port = port;
    return true;
}

std::string normalize(const std::string &input, size_t max_length)
{
    const size_t first = input.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    std::string url = input.substr(first, input.find_last_not_of(" \t\r\n") - first + 1);
    for (const char c : url) {
        if (c <= ' ' || c > '~' || c == '"' || c == '\\' || c == '?' || c == '#') {
            return "";
        }
    }
    if (url.find("://") == std::string::npos) {
        url.insert(0, "http://");
    }
    Endpoint endpoint;
    if (url.compare(0, 4, "http") != 0 || !parse_endpoint(url, endpoint)) {
        return "";
    }
    const size_t path = url.find('/', url.find("://") + 3);
    if (path == std::string::npos) {
        url += "/api/ota/";
    } else if (path == url.size() - 1) {
        url += "api/ota/";
    } else if (url.back() != '/') {
        url += '/';
    }
    return url.size() <= max_length ? url : "";
}

std::string find_websocket(const std::string &text)
{
    size_t start = text.find("ws://");
    const size_t secure = text.find("wss://");
    if (secure < start) {
        start = secure;
    }
    if (start == std::string::npos) {
        return "";
    }
    size_t end = start;
    while (end < text.size() && text[end] > ' ' && text[end] <= '~' &&
            strchr("\"'<>,", text[end]) == nullptr) {
        ++end;
    }
    return text.substr(start, end - start);
}

} // namespace ai_server
