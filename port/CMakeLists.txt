cmake_minimum_required(VERSION 3.16)
project(flipperpi_os C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_compile_options(
    -O2 -Wall -Wno-unused-function -Wno-unused-parameter -Wno-incompatible-pointer-types
    -pthread -ffunction-sections -fdata-sections
    "SHELL:-include stdint.h" "SHELL:-include stddef.h" "SHELL:-include furi_config.h"
)
add_link_options(-Wl,--gc-sections)

set(FW_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../firmware")

file(GLOB U8G2_SOURCES "${FW_DIR}/lib/u8g2/*.c")
list(FILTER U8G2_SOURCES EXCLUDE REGEX "u8g2_glue\\.c$")

add_executable(flipperpi_os
    src/main.c
    src/fb_linux.c
    src/furi_rtos_posix.c
    src/hal_linux.c
    src/ipc_bridge.c
    src/storage_posix.c
    src/subghz_sdr.c
    assets/assets_icons.c
    "${FW_DIR}/furi/core/string.c"
    "${FW_DIR}/furi/core/pubsub.c"
    "${FW_DIR}/furi/core/record.c"
    "${FW_DIR}/lib/datetime/datetime.c"
    "${FW_DIR}/lib/toolbox/compress.c"
    "${FW_DIR}/lib/heatshrink/heatshrink_decoder.c"
    "${FW_DIR}/applications/services/gui/canvas.c"
    "${FW_DIR}/applications/services/gui/elements.c"
    "${FW_DIR}/applications/services/gui/icon.c"
    "${FW_DIR}/applications/services/gui/icon_animation.c"
    "${FW_DIR}/applications/services/gui/view.c"
    "${FW_DIR}/applications/services/gui/scene_manager.c"
    ${U8G2_SOURCES}
)

target_include_directories(flipperpi_os PRIVATE
    include
    assets
    "${FW_DIR}"
    "${FW_DIR}/furi"
    "${FW_DIR}/lib"
    "${FW_DIR}/lib/toolbox"
    "${FW_DIR}/lib/datetime"
    "${FW_DIR}/lib/mlib"
    "${FW_DIR}/lib/u8g2"
    "${FW_DIR}/applications/services"
    "${FW_DIR}/targets/furi_hal_include"
)

target_link_libraries(flipperpi_os PRIVATE pthread m rt)
