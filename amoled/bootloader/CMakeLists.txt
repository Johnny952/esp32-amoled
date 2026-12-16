# Bootloader de arranque doble para ESP32-S3-Touch-AMOLED-1.75C.
# Solo interesan build/bootloader/bootloader.bin y build/partition_table/partition-table.bin:
# la app "main" es un relleno mínimo que nunca se graba.
cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(amoled_multiboot)
