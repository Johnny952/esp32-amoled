idf_component_register(
    SRCS "TamaPokeLauncher.cpp" "assets/img_app_tamapoke.c"
    INCLUDE_DIRS "."
    REQUIRES brookesia_core esp32_s3_touch_amoled_1_75
    PRIV_REQUIRES esp_partition xiaozhi-fonts
    WHOLE_ARCHIVE
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
