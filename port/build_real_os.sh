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
  -I"$FW_DIR/lib/flipper_format"
  -I"$FW_DIR/lib/subghz" -I"$FW_DIR/lib/drivers"
  -I"$FW_DIR/lib/infrared" -I"$FW_DIR/lib/infrared/encoder_decoder" -I"$FW_DIR/lib/infrared/signal" -I"$FW_DIR/lib/infrared/worker"
  -I"$FW_DIR/lib/ble_profile" -I"$FW_DIR/targets/f7/ble_glue"
  -I"$FW_DIR/lib/nfc" -I"$FW_DIR/lib/bit_lib" -I"$FW_DIR/lib/flipper_application"
  -I"$FW_DIR/lib/mlib" -I"$FW_DIR/lib/u8g2"
  -I"$FW_DIR/applications/services"
  -I"$FW_DIR/applications/main"
  -I"$FW_DIR/applications/settings"
  -I"$FW_DIR/targets/furi_hal_include"
)
CFLAGS=(-std=gnu11 -O2 -g -Wno-incompatible-pointer-types -pthread
  -ffunction-sections -fdata-sections
  -include stdint.h -include stddef.h -include furi_config.h
  -include furi_hal_random.h -include furi_hal_crypto.h
  -include furi/core/string.h -include furi/core/check.h -include furi/core/event_loop.h)

compile_dir() {
  local out="$1"; local extra_inc="$2"; shift 2
  rm -rf "$out"
  mkdir -p "$out"
  for f in "$@"; do
    [ -f "$f" ] || continue
    local b; b=$(basename "$f" .c)
    gcc "${CFLAGS[@]}" "${INC[@]}" ${extra_inc:+-I"$extra_inc"} -c "$f" -o "$out/${b}.o"
  done
}

echo "[BUILD] Refreshing base CMake objects..."
cmake -B build -G Ninja >/dev/null
cmake --build build -j4 >/dev/null

echo "[BUILD] Compiling unmodified Flipper stock services & apps from $FW_DIR..."
compile_dir obj_modules/widget_elements "" "$FW_DIR"/applications/services/gui/modules/widget_elements/*.c
compile_dir obj_services/desktop_srv "$FW_DIR/applications/services/desktop" \
  "$FW_DIR"/applications/services/desktop/*.c \
  "$FW_DIR"/applications/services/desktop/helpers/*.c \
  "$FW_DIR"/applications/services/desktop/scenes/*.c \
  "$FW_DIR"/applications/services/desktop/animations/*.c \
  "$FW_DIR"/applications/services/desktop/animations/views/*.c
gcc "${CFLAGS[@]}" "${INC[@]}" -c assets/assets_dolphin_internal.c -o obj_services/desktop_srv/assets_dolphin_internal.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c assets/assets_dolphin_blocking.c -o obj_services/desktop_srv/assets_dolphin_blocking.o
compile_dir obj_services/desktop_extra "$FW_DIR/applications/services/desktop" \
  "$FW_DIR/applications/services/desktop/views/desktop_view_debug.c" \
  "$FW_DIR"/lib/flipper_format/*.c \
  "$FW_DIR/lib/toolbox/stream/stream.c" \
  "$FW_DIR/lib/toolbox/stream/file_stream.c" \
  "$FW_DIR/lib/toolbox/stream/buffered_file_stream.c" \
  "$FW_DIR/lib/toolbox/stream/stream_cache.c" \
  "$FW_DIR/lib/toolbox/stream/string_stream.c" \
  "$FW_DIR/lib/toolbox/manchester_decoder.c" \
  "$FW_DIR/lib/toolbox/manchester_encoder.c" \
  "$FW_DIR/lib/toolbox/varint.c" \
  "$FW_DIR/lib/bit_lib/bit_lib.c" \
  "$FW_DIR/lib/toolbox/hex.c" \
  "$FW_DIR/lib/toolbox/strint.c"
compile_dir obj_apps/archive "$FW_DIR/applications/main/archive" \
  "$FW_DIR"/applications/main/archive/*.c \
  "$FW_DIR"/applications/main/archive/helpers/*.c \
  "$FW_DIR"/applications/main/archive/scenes/*.c \
  "$FW_DIR"/applications/main/archive/views/*.c
compile_dir obj_apps/desktop_settings "$FW_DIR/applications/settings/desktop_settings" \
  "$FW_DIR"/applications/settings/desktop_settings/*.c \
  "$FW_DIR"/applications/settings/desktop_settings/scenes/*.c \
  "$FW_DIR"/applications/settings/desktop_settings/views/*.c
compile_dir obj_apps/storage_settings "$FW_DIR/applications/settings/storage_settings" \
  "$FW_DIR"/applications/settings/storage_settings/*.c \
  "$FW_DIR"/applications/settings/storage_settings/scenes/*.c
mkdir -p obj_apps/settings_extra
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/value_index.c" -o obj_apps/settings_extra/value_index.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/applications/services/gui/modules/button_panel.c" -o obj_apps/settings_extra/button_panel.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/applications/services/gui/modules/button_menu.c" -o obj_apps/settings_extra/button_menu.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/applications/services/gui/modules/text_box.c" -o obj_apps/settings_extra/text_box.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/args.c" -o obj_apps/settings_extra/args.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/settings_helpers/submenu_based.c" -o obj_apps/settings_extra/submenu_based.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/applications/services/locale/locale.c" -o obj_apps/settings_extra/locale.o
for f in "$FW_DIR"/applications/settings/clock_settings/*.c \
         "$FW_DIR"/applications/settings/clock_settings/scenes/*.c \
         "$FW_DIR"/applications/settings/clock_settings/views/*.c; do
  [ -f "$f" ] || continue
  gcc "${CFLAGS[@]}" "${INC[@]}" -I"$FW_DIR/applications/settings/clock_settings" -c "$f" -o "obj_apps/settings_extra/clk_$(basename "$f" .c).o"
done
for f in "$FW_DIR"/applications/settings/power_settings_app/*.c \
         "$FW_DIR"/applications/settings/power_settings_app/scenes/*.c \
         "$FW_DIR"/applications/settings/power_settings_app/views/*.c; do
  [ -f "$f" ] || continue
  gcc "${CFLAGS[@]}" "${INC[@]}" -I"$FW_DIR/applications/settings/power_settings_app" -c "$f" -o "obj_apps/settings_extra/pwr_$(basename "$f" .c).o"
done
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/applications/settings/system/system_settings.c" -o obj_apps/system_settings.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/applications/settings/notification_settings/notification_settings_app.c" -o obj_apps/notification_settings_app.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/applications/settings/expansion_settings_app/expansion_settings_app.c" -o obj_apps/expansion_settings_app.o
compile_dir obj_apps/gpio "$FW_DIR/applications/main/gpio" \
  "$FW_DIR/applications/main/gpio/gpio_app.c" \
  "$FW_DIR/applications/main/gpio/gpio_items.c" \
  "$FW_DIR"/applications/main/gpio/scenes/*.c \
  "$FW_DIR"/applications/main/gpio/views/*.c
compile_dir obj_apps/ibutton "$FW_DIR/applications/main/ibutton" \
  $(find "$FW_DIR/applications/main/ibutton" -name "*.c" | sort)
compile_dir obj_apps/lib_ibutton "$FW_DIR/lib/ibutton" \
  $(find "$FW_DIR/lib/ibutton" -name "*.c" ! -name "*worker*.c" | sort)
compile_dir obj_apps/lfrfid "$FW_DIR/applications/main/lfrfid" \
  $(find "$FW_DIR/applications/main/lfrfid" -name "*.c" | sort)
compile_dir obj_apps/lib_lfrfid "$FW_DIR/lib/lfrfid" \
  $(find "$FW_DIR/lib/lfrfid" -name "*.c" ! -name "*worker*.c" ! -name "lfrfid_raw_file.c" | sort)
compile_dir obj_apps/subghz "$FW_DIR/applications/main/subghz" \
  $(find "$FW_DIR/applications/main/subghz" -name "*.c" | sort)
compile_dir obj_apps/lib_subghz "$FW_DIR/lib/subghz" \
  $(find "$FW_DIR/lib/subghz" -name "*.c" ! -name "subghz_keystore.c" | sort)
compile_dir obj_apps/infrared "$FW_DIR/applications/main/infrared" \
  $(find "$FW_DIR/applications/main/infrared" -name "*.c" | sort)
compile_dir obj_apps/lib_infrared "$FW_DIR/lib/infrared" \
  $(find "$FW_DIR/lib/infrared" -name "*.c" | sort)
compile_dir obj_apps/u2f "$FW_DIR/applications/main/u2f" \
  $(find "$FW_DIR/applications/main/u2f" -name "*.c" | sort)
compile_dir obj_apps/bad_usb "$FW_DIR/applications/main/bad_usb" \
  $(find "$FW_DIR/applications/main/bad_usb" -name "*.c" | sort)
compile_dir obj_apps/nfc "$FW_DIR/applications/main/nfc" \
  $(find "$FW_DIR/applications/main/nfc" -name "*.c" ! -path "*/plugins/*" ! -name "*cli*.c" | sort)
compile_dir obj_apps/lib_nfc "$FW_DIR/lib/nfc" \
  $(find "$FW_DIR/lib/nfc" -name "*.c" | sort)
compile_dir obj_apps/lib_bit_lib "$FW_DIR/lib/bit_lib" \
  "$FW_DIR/lib/toolbox/bit_buffer.c" \
  "$FW_DIR/lib/toolbox/simple_array.c" \
  "$FW_DIR/lib/toolbox/keys_dict.c"
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/name_generator.c" -o obj_apps/settings_extra/name_generator.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/protocols/protocol_dict.c" -o obj_apps/settings_extra/protocol_dict.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/pretty_format.c" -o obj_apps/settings_extra/pretty_format.o

echo "[BUILD] Compiling FlipperPi port layer..."
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/main_real_os.c       -o obj_services/main_real_os.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/fb_linux.c           -o obj_services/fb_linux.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/subghz_sdr.c         -o obj_services/subghz_sdr.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/bt_pair_app.c        -o obj_services/bt_pair_app.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/flipper_os_glue.c    -o obj_services/flipper_os_glue.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/furi_posix_rtos_ext.c -o obj_services/furi_posix_rtos_ext.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/furi_rtos_posix.c    -o obj_services/furi_rtos_posix_bt.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/storage_posix.c      -o obj_services/storage_posix.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/hw_workers_linux.c   -o obj_services/hw_workers_linux.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/subghz_hal_linux.c   -o obj_services/subghz_hal_linux.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c src/nfc_hal_linux.c      -o obj_services/nfc_hal_linux.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/saved_struct.c" -o obj_services/saved_struct.o
gcc "${CFLAGS[@]}" "${INC[@]}" -c "$FW_DIR/lib/toolbox/path.c"         -o obj_services/path.o
gcc -std=gnu11 -O2 -I"$FW_DIR/lib/heatshrink" -c "$FW_DIR/lib/heatshrink/heatshrink_encoder.c" -o obj_services/heatshrink_encoder.o

echo "[BUILD] Linking build/flipperpi_real_os.new..."
gcc -no-pie -g -Wl,--gc-sections -Wl,--wrap=malloc -o build/flipperpi_real_os.new \
  obj_services/main_real_os.o \
  obj_services/fb_linux.o \
  obj_services/subghz_sdr.o \
  obj_services/bt_pair_app.o \
  build/CMakeFiles/flipperpi_os.dir/src/ipc_bridge.c.o \
  obj_services/furi_rtos_posix_bt.o \
  build/CMakeFiles/flipperpi_os.dir/src/hal_linux.c.o \
  obj_services/storage_posix.o \
  obj_services/hw_workers_linux.o \
  obj_services/subghz_hal_linux.o \
  obj_services/nfc_hal_linux.o \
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
  obj_modules/byte_input.o \
  obj_modules/loading.o \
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
  obj_apps/expansion_settings_app.o \
  obj_apps/desktop_settings/*.o \
  obj_apps/gpio/*.o \
  obj_apps/ibutton/*.o \
  obj_apps/lib_ibutton/*.o \
  obj_apps/lfrfid/*.o \
  obj_apps/lib_lfrfid/*.o \
  obj_apps/subghz/*.o \
  obj_apps/lib_subghz/*.o \
  obj_apps/infrared/*.o \
  obj_apps/lib_infrared/*.o \
  obj_apps/u2f/*.o \
  obj_apps/bad_usb/*.o \
  obj_apps/nfc/*.o \
  obj_apps/lib_nfc/*.o \
  obj_apps/lib_bit_lib/*.o \
  obj_apps/archive/*.o \
  obj_services/desktop_srv/*.o \
  obj_services/desktop_view_*.o \
  obj_services/desktop_extra/*.o \
  -lpthread -lm -lrt -lmbedcrypto -lmbedtls

mv -f build/flipperpi_real_os.new build/flipperpi_real_os
ls -lh build/flipperpi_real_os
echo "[BUILD] SUCCESS"
