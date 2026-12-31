# FlipperPi Port Architecture & Patches (`PORT_PATCHES.md`)

All Raspberry Pi 5 specific code lives **completely outside** `~/flipperpi/firmware` so pulling, switching, or updating `flipperzero-firmware` (Official, Unleashed, Momentum, etc.) **never** wipes out any Pi features.

## Directory Separation
- `~/flipperpi/firmware/` — **Unmodified upstream `flipperzero-firmware` source tree** (safe to `git checkout` / update).
- `~/flipperpi/port/` — **All Pi 5 native `aarch64` port code, HAL shims, and custom apps.**
- `~/flipperpi/*.py` — **BlueZ BLE RPC bridge, USB/BT keyboard `evdev` daemon, and web remote viewer.**
- `~/flipperpi/sd_root/` — Persistent `/ext` storage (mounted for Archive, Sub-GHz captures, `/ext/update/`).
- `~/flipperpi/int_root/` — Persistent `/int` storage (e.g. real `/int/.dolphin.state`).

## Pi-Specific Additions (Preserved Across Firmware Updates)
| File | Purpose |
|---|---|
| `port/include/furi_config.h`, `cmsis_compiler.h` | Linux/glibc compatibility macros & thread priority config |
| `port/include/furi_hal_*.h` | Clean Linux HAL headers (`gpio`, `resources`, `rtc`, `power`, `clock`, `version`, `spi`, `i2c`, `bt`, `pwm`, `rfid`, `ibutton`, `subghz`) — swap seam for future bare-metal Pi 5 (BCM2712/RP1) |
| `port/src/subghz_hal_linux.c` | Linux Sub-GHz HAL backend (`furi_hal_subghz_*`, `cc1101_*` no-ops, TX cleanly no-op without changing UI, portable C `subghz_keystore_*` replacing ARMv7-M asm, `subghz_device_registry_*`) so the real unmodified `Sub-GHz` app (37 files + 72 `lib/subghz` files) runs 1:1 |
| `port/include/hid_usage_*.h` | Standard USB-IF HID usage tables (`desktop`, `button`, `keyboard`, `consumer`, `led`) enabling real unmodified `Bad USB` (19 files) and `U2F` (8 files, linked against `libmbedcrypto`/`libmbedtls`) |
| `port/src/nfc_hal_linux.c` | Clean Linux NFC HAL no-ops (`furi_hal_nfc_*`, plugin resolver, `storage_common_copy`, `loader_enqueue_launch`) so the real unmodified `NFC` app (169 core files + 90 `lib/nfc` files) runs 1:1 |
| `port/src/hw_workers_linux.c` | Clean Linux no-op hardware workers (`ibutton_worker_*`, `lfrfid_worker_*`, `onewire_*`, `furi_hal_infrared_*`, `furi_hal_hid_*`, `ble_profile_hid_*`, `bt_*`, `rpc_system_app_*`, `furi_stream_buffer_*`) so real unmodified `iButton`, `125 kHz RFID`, `Infrared`, `Bad USB`, and `U2F` apps run 1:1 |
| `port/src/furi_rtos_posix.c` | POSIX/pthreads backend for `FuriMutex`, `FuriSemaphore`, `FuriMessageQueue`, kernel ticks, log, crash |
| `port/src/furi_posix_rtos_ext.c` | POSIX/pthreads backend for `FuriThread`, `FuriEventFlag`, `FuriTimer`, thread-safe `FuriEventLoop` (with queued `furi_event_loop_pend_callback`) |
| `port/src/hal_linux.c` | Linux RTC, CPU temp, power/battery status, `input_pins[]` |
| `port/src/fb_linux.c` | Direct `/dev/fb0` (1920×1080 RGB565) renderer with true Flipper LCD polarity (black pixels on `#FF8200` orange backlight) |
| `port/src/ipc_bridge.c` | Non-blocking multi-client Unix socket `/tmp/flipperpi.sock` (up to 16 simultaneous clients) |
| `port/src/storage_posix.c` | POSIX implementation of Flipper `storage_*` API mapped to `sd_root` & `int_root` with path-traversal protection |
| `port/src/subghz_sdr.c` | Live **RTL-SDR Blog V4** (`rtl_433`) receive-only Sub-GHz backend with gain control, signal history, and JSONL logging to `/ext/subghz/rtl_433.jsonl` |
| `port/src/bt_pair_app.c` | **`Settings → Bluetooth`** scanner/pairing app (filters unnamed MAC-only entries, refcounted async threads, works with Bluetooth keyboards) |
| `port/src/flipper_os_glue.c` | App registry (`FLIPPER_APPS[]`: **8/8 real unmodified main apps** — Sub-GHz, 125 kHz RFID, NFC, Infrared, GPIO, iButton, Bad USB, U2F + Archive + Passport; **zero `show_hw_dialog()` placeholders**; `FLIPPER_SETTINGS_APPS[]`: **10/10** — Bluetooth, Clock & Alarm, Desktop, LCD and Notifications, Storage, Power, System, Expansion Modules, About), `-Wl,--wrap=malloc` zero-init matching Flipper `memmgr`, single-app launch guard, `Apps` `/ext/apps` file browser, real Linux `power_get_info` (Pi 5 CPU temp & `EXT5V_V`), real `storage_sd_info` (`statvfs`), `u8g2_Setup_st756x_flipper` hook |
| `port/src/main_real_os.c` | Boots real unmodified `dolphin_srv`, `dialogs_srv`, `gui_srv`, `desktop_srv` (animated Dolphin home screen!), registers real status bar ViewPorts (`SD`, live BlueZ `BT`, `Battery`), opens `loader_menu` on `OK`, `Archive` on `Down`, `Passport` on `Up`, returns cleanly to Dolphin on `BACK`, forwards complete complementary `Press → Short → Release` `InputEvent` triplets |
| `port/build_real_os.sh` | Repeatable atomic build script (links with `-no-pie` so unmodified Flipper `uint32_t` scene-state pointers remain valid on `aarch64`, and `-Wl,--wrap=malloc`, outputs `build/flipperpi_real_os.new` then replaces binary on success) |
| `flipperpi/update_firmware.sh` | Safe source-based firmware updater with ref validation, `assets_icons` + Dolphin regen, non-destructive stock SD resource sync, smooth 0–100% live progress bar via `show_update_screen.py`, `.fw_info.json` version persistence, atomic rebuild with rollback on failure, and clean `flipperpi-os` + `flipperpi-ble` restart so the Android app reconnects and verifies the updated version |
| `flipperpi/ble_server.py` | BlueZ D-Bus GATT server (`Flipper Pi0`, `DisplayYesNo` agent, dynamic 4-part `SW_REV` `00002a28` read from `int_root/.fw_info.json` matching `FirmwareVersionBuilderApiImpl`, `SerialFlowChar` RX flow-control credit refresh, requires `DeviceID = false` in `/etc/bluetooth/main.conf`) |
| `flipperpi/ble_bridge.py` | Flipper Protobuf RPC bridge (real POSIX storage, single-file `lsWithMd5`, Remote Control streaming, `gui_start_virtual_display_request`, `system_protobuf_version_request`, dynamic `DEVICE_PROPS` + `devinfo.*` property lookup from `.fw_info.json`, fixed `parse_update_ref()` preferring update folder name over `Version: 2` manifest format version, staged `system_update_request` + `system_reboot_request(UPDATE)`, `system_play_audiovisual_alert_request`) |
| `flipperpi/kbd_input.py` | Multi-device hot-plug `evdev` USB/Bluetooth keyboard daemon (skips `vc4-hdmi*`) |
| `flipperpi/web_remote.py` | Live web remote viewer on port `8080` |

## System-Level Configuration on Pi 5
- `/etc/bluetooth/main.conf`: `DeviceID = false` (prevents BlueZ duplicate `0000180a` PnP ID service shadowing Flipper's RPC version characteristic)
- `/etc/systemd/system/flipperpi-{os,ble,kbd,web}.service`: auto-start on boot (`flipperpi-os` waits for `/dev/fb0` via `ExecStartPre`)
- `getty@tty1.service`: disabled so Debian CLI never draws over `/dev/fb0`
