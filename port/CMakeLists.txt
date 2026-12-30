cmake_minimum_required(VERSION 3.16)
project(flipperpi_os C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_compile_options(-O2 -Wall -Wno-unused-function -Wno-unused-parameter -pthread -ffunction-sections -fdata-sections)
add_link_options(-Wl,--gc-sections)

set(FW_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../firmware")

file(GLOB U8G2_SOURCES "${FW_DIR}/lib/u8g2/*.c")
list(FILTER U8G2_SOURCES EXCLUDE REGEX "u8g2_glue\\.c$")

add_executable(flipperpi_os
    src/main.c
    src/fb_linux.c
    src/furi_posix.c
    src/ipc_bridge.c
    ${U8G2_SOURCES}
)

target_include_directories(flipperpi_os PRIVATE
    include
    "${FW_DIR}/lib/u8g2"
    "${FW_DIR}/lib/mlib"
    "${FW_DIR}/furi"
)

target_link_libraries(flipperpi_os PRIVATE pthread m rt)
