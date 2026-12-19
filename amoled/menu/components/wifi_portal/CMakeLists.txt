idf_component_register(
    SRCS "wifi_portal.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi esp_netif esp_event
    PRIV_REQUIRES ai_server system_status esp_http_server cjson lwip esp_timer esp_hw_support
    EMBED_FILES "www/index.html"
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
