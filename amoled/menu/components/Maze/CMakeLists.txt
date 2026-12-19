idf_component_register(
    SRCS "Maze.cpp" "MazeWorld.cpp" "assets/img_app_maze.c"
    INCLUDE_DIRS "."
    REQUIRES brookesia_core qmi8658
    PRIV_REQUIRES esp32_s3_touch_amoled_1_75 nvs_flash xiaozhi-fonts
    WHOLE_ARCHIVE
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
