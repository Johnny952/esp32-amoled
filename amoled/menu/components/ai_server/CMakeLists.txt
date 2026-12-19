idf_component_register(
    SRCS "ai_server.cpp" "ai_server_url.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES nvs_flash esp_http_client lwip mbedtls
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
