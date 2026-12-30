# Flipper OS on Raspberry Pi 5 (FlipperPi)

An unofficial, native `aarch64` Linux port layer for running unmodified [`flipperzero-firmware`](https://github.com/flipperdevices/flipperzero-firmware) OS services and stock apps on a **Raspberry Pi 5**.

> **Important:** This repository does **NOT** redistribute Flipper Zero firmware source code, protobuf definitions, icon packs, or Dolphin animation assets. You clone the upstream repositories yourself and build locally.

## Disclaimer & Liability Notice

**USE AT YOUR OWN RISK.** This software is provided **"AS IS"**, without warranty of any kind, express or implied, including but not limited to merchantability, fitness for a particular purpose, and non-infringement (see [LICENSE](LICENSE), GNU GPL v3.0).

The authors and contributors are **NOT responsible or liable** for:
- Any damage to hardware (Raspberry Pi 5, micro-HDMI ports, power supplies, SD cards, GPIO pins, Bluetooth/USB peripherals, or SDR dongles).
- Data loss, corrupted filesystems, or bricked configurations.
- Any unlawful or unauthorized use of radio, Bluetooth, or security tools. The RTL-SDR Sub-GHz backend is **receive-only**; you are solely responsible for complying with local laws and regulations governing radio reception and device testing.

## Trademark & Affiliation

This is an **unofficial community project** and is **not** affiliated with, endorsed by, or sponsored by Flipper Devices Inc. "Flipper", "Flipper Zero", and related marks belong to their respective owners.

## Credits & Hardware Tested

This port layer was **fully written by an AI agent (Gemini Helium (Medium))** and **tested on real hardware by a human**.

### Exact Hardware Used for Testing
- **Single-board computer:** Raspberry Pi 5 — 8GB (BCM2712 / RP1, running Raspberry Pi OS Lite 64-bit, Debian 13 `trixie`, kernel `6.18.65+rpt-rpi-2712`)
  - *Hardware note:* The test board's CPU chip was reflowed to repair it; micro-HDMI 2 is broken and micro-HDMI 1 is marginal.
- **SDR dongle (Sub-GHz RX):** RTL-SDR Blog V4 (Realtek RTL2838 / Rafael Micro R828D tuner, `0bda:2838`)
- **Mobile client:** Official Flipper Zero Android App (real Android phone over BlueZ BLE)
- **Input:** USB / Bluetooth keyboards (`evdev`) and the web remote viewer

## License

This port layer is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [LICENSE](LICENSE) — to remain compatible with upstream `flipperzero-firmware` (also GPL-3.0).

## What's Included

All Pi-specific code lives cleanly outside `flipperzero-firmware` so upstream updates never overwrite your port additions (see [PORT_PATCHES.md](PORT_PATCHES.md)):

- **Native `aarch64` POSIX/Linux port (`port/`):**
  - FreeRTOS-compatible `pthreads` backend (`FuriMutex`, `FuriSemaphore`, `FuriMessageQueue`, `FuriThread`, `FuriEventFlag`, `FuriTimer`, thread-safe `FuriEventLoop`)
  - `-Wl,--wrap=malloc` zero-initializing wrapper matching Flipper's `memmgr` guarantee
  - Direct `/dev/fb0` renderer (true Flipper LCD polarity: black pixels on `#FF8200` orange backlight)
  - Multi-client Unix socket IPC bridge (`/tmp/flipperpi.sock`)
  - POSIX storage backend (`sd_root` → `/ext`, `/any`; `int_root` → `/int`) with path-traversal protection and real `ftruncate()`
  - Linux HAL shims (real RTC + persistent `/int/.rtc_settings`, live Pi 5 CPU temp & `EXT5V_V` USB-PD rail voltage via `vcgencmd`)
  - Live **RTL-SDR Blog V4** receive-only Sub-GHz backend (`rtl_433`) wired into the **real unmodified `Sub-GHz` app** (`Read` / `Read RAW` / `Saved` / `Add Manually` / `Config` — TX cleanly no-ops)
  - **`Settings → Bluetooth`** scanner & pairing app (filters MAC-only entries, strict MAC validation, timeouts, `*` paired markers)
  - Self-contained atomic build script (`port/build_real_os.sh`, `-no-pie` so unmodified Flipper `uint32_t` scene-state pointers stay valid on `aarch64`) that compiles unmodified upstream `desktop_srv` (animated Dolphin home screen + status bar), `gui_srv`, `dolphin_srv`, `dialogs_srv`, **all 8/8 main apps** (`Sub-GHz`, `125 kHz RFID`, `NFC`, `Infrared`, `GPIO`, `iButton`, `Bad USB`, `U2F`), `Archive`, `Passport`, and **10/10** stock Settings apps — with **zero** placeholder UIs
- **Linux companion daemons (`flipperpi/`):**
  - BlueZ D-Bus GATT server (`ble_server.py`) & Flipper Protobuf RPC bridge (`ble_bridge.py`) with real POSIX storage, Remote Control streaming, `system_protobuf_version_request`, `system_update_request`, `system_reboot_request`, and `system_play_audiovisual_alert_request`
  - Hot-plug multi-device `evdev` USB/Bluetooth keyboard daemon (`kbd_input.py`)
  - Lightweight web remote viewer with PNG caching and browser keyboard support (`web_remote.py`, port `8080`)
  - Safe source-based firmware updater with automatic rollback on build failure (`update_firmware.sh`)

## Build & Setup Overview

1. Clone upstream on your Pi 5:
   ```bash
   mkdir -p ~/flipperpi
   git clone --depth 1 --recurse-submodules https://github.com/flipperdevices/flipperzero-firmware.git ~/flipperpi/firmware
   ```
2. Copy `port/` to `~/flipperpi/port` and `flipperpi/*.py` + `flipperpi/update_firmware.sh` to `~/flipperpi/`.
3. Generate assets from your upstream clone:
   ```bash
   cd ~/flipperpi/firmware
   python3 scripts/assets.py icons assets/icons ~/flipperpi/port/assets
   python3 scripts/assets.py dolphin -s dolphin_internal assets/dolphin/internal ~/flipperpi/port/assets
   python3 scripts/assets.py dolphin -s dolphin_blocking assets/dolphin/blocking ~/flipperpi/port/assets
   ```
4. Build natively on the Pi 5 (requires `gcc`, `cmake`, `ninja-build`, `libmbedtls-dev`, `python3`, `rtl-sdr`, `rtl-433`):
   ```bash
   chmod +x ~/flipperpi/port/build_real_os.sh
   ~/flipperpi/port/build_real_os.sh
   ```
5. For BlueZ BLE RPC compatibility with the official Android app, set `DeviceID = false` in `/etc/bluetooth/main.conf` (prevents BlueZ's duplicate PnP ID service from shadowing Flipper's RPC version characteristic).

See [PORT_PATCHES.md](PORT_PATCHES.md) for the complete file map and system-level configuration details.
