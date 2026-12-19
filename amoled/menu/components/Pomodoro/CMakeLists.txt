idf_component_register(
    SRCS "Pomodoro.cpp" "PomodoroClock.cpp" "Chime.cpp" "assets/img_app_pomodoro.c"
    INCLUDE_DIRS "."
    REQUIRES brookesia_core
    PRIV_REQUIRES DigitFont bsp_extra esp32_s3_touch_amoled_1_75 nvs_flash xiaozhi-fonts
    WHOLE_ARCHIVE
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
