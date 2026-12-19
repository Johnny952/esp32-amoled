idf_component_register(
    SRCS "Game2048.cpp" "Board2048.cpp" "assets/img_app_2048.c"
    INCLUDE_DIRS "."
    REQUIRES brookesia_core
    PRIV_REQUIRES nvs_flash xiaozhi-fonts
    WHOLE_ARCHIVE
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
