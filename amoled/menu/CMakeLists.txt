cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32-s3-touch-amoled-brookesia)

# mcp-c-sdk 2.0.1 contains bounded strncpy calls that GCC 14 cannot prove are
# terminated.  Keep the compatibility exception local to that managed target;
# project sources retain the normal warnings-as-errors policy.
if(TARGET __idf_espressif__mcp-c-sdk AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
    target_compile_options(__idf_espressif__mcp-c-sdk PRIVATE
        -Wno-error=stringop-truncation
    )
endif()
