#!/usr/bin/env bash
set -euo pipefail

PORT_DIR="$HOME/flipperpi/port"
FW_DIR="$HOME/flipperpi/firmware"
cd "$PORT_DIR"

mkdir -p build obj_services obj_modules obj_apps assets

INC=(
  -Iinclude -Iassets
  -I"$FW_DIR" -I"$FW_DIR/furi" -I"$FW_DIR/lib"
  -I"$FW_DIR/lib/toolbox" -I"$FW_DIR/lib/datetime"
  -I"$FW_DIR/lib/mlib" -I"$FW_DIR/lib/u8g2"
  -I"$FW_DIR/applications/services"
  -I"$FW_DIR/applications/main"
  -I"$FW_DIR/targets/furi_hal_include"
)
CFLAGS=(-std=gnu11 -O2 -g -Wno-incompatible-pointer-types -pthread
  -ffunction-sections -fdata-sections
  -include stdint.h -include stddef.h -include furi_config.h
  -include furi/core/string.h -include furi/core/event_loop.h)

echo "[BUILD] Refreshing base CMake objects..."
cmake -B build -G Ninja >/dev/null
cmake --build build -j4 >/dev/null

echo "[BUILD] Compiling FlipperPi port layer..."
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/main_real_os.c       -o obj_services/main_real_os.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/fb_linux.c           -o obj_services/fb_linux.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/subghz_sdr.c         -o obj_services/subghz_sdr.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/bt_pair_app.c        -o obj_services/bt_pair_app.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/flipper_os_glue.c    -o obj_services/flipper_os_glue.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/furi_posix_rtos_ext.c -o obj_services/furi_posix_rtos_ext.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/furi_rtos_posix.c    -o obj_services/furi_rtos_posix_bt.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/storage_posix.c      -o obj_services/storage_posix.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/saved_struct.c" -o obj_services/saved_struct.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/path.c"         -o obj_services/path.o
gcc -std=gnu11 -O2 -I"$FW_DIR/lib/heatshrink" -c "$FW_DIR/lib/heatshrink/heatshrink_encoder.c" -o obj_services/heatshrink_encoder.o

echo "[BUILD] Linking build/flipperpi_real_os.new..."
gcc -g -Wl,--gc-sections -Wl,--wrap=malloc -o build/flipperpi_real_os.new \
  obj_services/main_real_os.o \
  obj_services/fb_linux.o \
  obj_services/subghz_sdr.o \
  obj_services/bt_pair_app.o \
  build/CMakeFiles/flipperpi_os.dir/src/ipc_bridge.c.o \
  obj_services/furi_rtos_posix_bt.o \
  build/CMakeFiles/flipperpi_os.dir/src/hal_linux.c.o \
  obj_services/storage_posix.o \
  obj_services/saved_struct.o \
  obj_services/path.o \
  build/CMakeFiles/flipperpi_os.dir/assets/assets_icons.c.o \
  build/CMakeFiles/flipperpi_os.dir/home/pi/flipperpi/firmware/furi/core/*.o \
  build/CMakeFiles/flipperpi_os.dir/home/pi/flipperpi/firmware/lib/datetime/*.o \
  build/CMakeFiles/flipperpi_os.dir/home/pi/flipperpi/firmware/lib/toolbox/*.o \
  build/CMakeFiles/flipperpi_os.dir/home/pi/flipperpi/firmware/lib/heatshrink/*.o \
  build/CMakeFiles/flipperpi_os.dir/home/pi/flipperpi/firmware/applications/services/gui/*.o \
  build/CMakeFiles/flipperpi_os.dir/home/pi/flipperpi/firmware/lib/u8g2/*.o \
  obj_services/furi_posix_rtos_ext.o \
  obj_services/heatshrink_encoder.o \
  obj_services/flipper_os_glue.o \
  obj_services/gui.o \
  obj_services/view_holder.o \
  obj_services/view_stack.o \
  obj_services/dialogs.o \
  obj_services/dialogs_api.o \
  obj_services/dialogs_module_message.o \
  obj_services/dialogs_module_file_browser.o \
  obj_modules/file_browser.o \
  obj_modules/file_browser_worker.o \
  obj_services/input.o \
  obj_services/dolphin.o \
  obj_services/dolphin_state.o \
  obj_services/dolphin_deed.o \
  obj_modules/menu.o \
  obj_modules/submenu.o \
  obj_modules/empty_screen.o \
  obj_modules/dialog_ex.o \
  obj_modules/variable_item_list.o \
  obj_modules/popup.o \
  obj_modules/widget.o \
  obj_modules/text_input.o \
  obj_modules/validators.o \
  obj_modules/widget_elements/*.o \
  view_port.o \
  view_dispatcher.o \
  obj_services/loader_menu.o \
  obj_services/notification_messages.o \
  obj_apps/passport.o \
  obj_apps/about.o \
  obj_apps/notification_settings_app.o \
  obj_apps/settings_extra/*.o \
  obj_apps/storage_settings/*.o \
  obj_apps/system_settings.o \
  obj_apps/desktop_settings/*.o \
  obj_apps/archive/*.o \
  obj_services/desktop_srv/*.o \
  obj_services/desktop_view_*.o \
  obj_services/desktop_extra/*.o \
  -lpthread -lm -lrt

mv -f build/flipperpi_real_os.new build/flipperpi_real_os
ls -lh build/flipperpi_real_os
echo "[BUILD] SUCCESS"
