idf_component_register(
    SRCS "ScreenClock.cpp" "ClockFace.cpp" "assets/img_app_clock.c"
    INCLUDE_DIRS "."
    REQUIRES brookesia_core
    PRIV_REQUIRES DigitFont nvs_flash system_status xiaozhi-fonts
    WHOLE_ARCHIVE
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
