#!/usr/bin/env python3
"""
FlipperPi 128x64 UI engine with direct Linux framebuffer (/dev/fb0) RGB565 output.
Renders in Flipper Zero orange (#FF8200) on black (#000000) scaled to 1920x1080.
"""
import mmap
import os
import threading
import time
import numpy as np
from PIL import Image, ImageDraw, ImageFont

W, H = 128, 64
FB_PATH = "/dev/fb0"
FB_W, FB_H = 1920, 1080
SCALE = 14  # 128*14 = 1792, 64*14 = 896
OFF_X = (FB_W - W * SCALE) // 2
OFF_Y = (FB_H - H * SCALE) // 2

# Flipper orange #FF8200 -> RGB565: R=31, G=32, B=0 -> 0xFC00
ORANGE_565 = np.uint16(0xFC00)
DARK_565 = np.uint16(0x1040)  # subtle amber border
BG_565 = np.uint16(0x0000)

MENU_ITEMS = [
    ("Sub-GHz", "Needs CC1101 (SPI)"),
    ("125 kHz RFID", "Needs RFID coil"),
    ("NFC", "Needs PN532/ST25R"),
    ("Infrared", "Needs IR LED/RX"),
    ("GPIO", "RP1 GPIO ready"),
    ("iButton", "Needs 1-Wire"),
    ("Bluetooth", "BLE Serial Active"),
    ("System Info", "RPi 5 8GB / Linux"),
    ("About", "FlipperPi OS v0.1"),
]


def read_cpu_temp():
    try:
        with open("/sys/class/thermal/thermal_zone0/temp", "r") as f:
            return int(f.read().strip()) / 1000.0
    except Exception:
        return 0.0


class FlipperUI:
    def __init__(self, device_name="Flipper Pi0", enable_fb=True):
        self.device_name = device_name
        self.enable_fb = enable_fb
        self.lock = threading.Lock()
        self.screen = "desktop"  # "desktop", "menu", "app"
        self.menu_idx = 0
        self.active_app = None
        self.bt_connected = False
        self.rpc_active = False
        self.last_input = ""
        self.image = Image.new("1", (W, H), 0)
        self.draw = ImageDraw.Draw(self.image)
        self.font = ImageFont.load_default()
        self.frame_callbacks = []
        self._fb_fd = None
        self._fb_map = None
        if self.enable_fb and os.path.exists(FB_PATH):
            try:
                self._fb_fd = os.open(FB_PATH, os.O_RDWR)
                self._fb_map = mmap.mmap(
                    self._fb_fd, FB_W * FB_H * 2, mmap.MAP_SHARED, mmap.PROT_WRITE
                )
            except Exception as e:
                print(f"[UI] Framebuffer unavailable: {e}")
                self._fb_map = None

    def add_frame_callback(self, cb):
        self.frame_callbacks.append(cb)

    def handle_key(self, key: str):
        """key in {'UP', 'DOWN', 'LEFT', 'RIGHT', 'OK', 'BACK'}"""
        with self.lock:
            self.last_input = key
            if self.screen == "desktop":
                if key in ("OK", "RIGHT", "DOWN"):
                    self.screen = "menu"
                elif key == "UP":
                    self.screen = "menu"
                    self.menu_idx = len(MENU_ITEMS) - 1
            elif self.screen == "menu":
                if key == "UP":
                    self.menu_idx = (self.menu_idx - 1) % len(MENU_ITEMS)
                elif key == "DOWN":
                    self.menu_idx = (self.menu_idx + 1) % len(MENU_ITEMS)
                elif key == "OK":
                    self.active_app = MENU_ITEMS[self.menu_idx]
                    self.screen = "app"
                elif key == "BACK":
                    self.screen = "desktop"
            elif self.screen == "app":
                if key == "BACK":
                    self.screen = "menu"
        self.render()

    def render(self):
        with self.lock:
            d = self.draw
            d.rectangle((0, 0, W - 1, H - 1), fill=0)

            # Status bar (top 11px)
            t_str = time.strftime("%H:%M")
            d.text((2, 1), t_str, fill=1, font=self.font)
            bt_str = "BT*" if self.bt_connected else "BT"
            d.text((48, 1), bt_str, fill=1, font=self.font)
            temp = read_cpu_temp()
            d.text((92, 1), f"{temp:.0f}C", fill=1, font=self.font)
            d.line((0, 12, W - 1, 12), fill=1)

            if self.screen == "desktop":
                d.rectangle((3, 16, W - 4, H - 4), outline=1)
                d.text((16, 22), self.device_name, fill=1, font=self.font)
                status = "RPC CONNECTED" if self.rpc_active else "BLE ADVERTISING"
                d.text((16, 36), status, fill=1, font=self.font)
                d.text((16, 48), "OK: Menu  Arrows", fill=1, font=self.font)

            elif self.screen == "menu":
                # Show 3 visible items centered around menu_idx
                start = max(0, min(self.menu_idx - 1, len(MENU_ITEMS) - 3))
                for i in range(3):
                    idx = start + i
                    if idx >= len(MENU_ITEMS):
                        break
                    y = 16 + i * 16
                    name, _ = MENU_ITEMS[idx]
                    if idx == self.menu_idx:
                        d.rectangle((2, y, W - 3, y + 13), fill=1)
                        d.text((8, y + 2), f"> {name}", fill=0, font=self.font)
                    else:
                        d.text((8, y + 2), f"  {name}", fill=1, font=self.font)

            elif self.screen == "app" and self.active_app:
                name, desc = self.active_app
                d.text((6, 17), name, fill=1, font=self.font)
                d.line((4, 28, W - 5, 28), fill=1)
                d.text((6, 34), desc, fill=1, font=self.font)
                d.text((6, 50), "BACK: Menu", fill=1, font=self.font)

            arr = np.array(self.image, dtype=np.uint8)

        self._flush_fb(arr)
        raw_1024 = self.get_flipper_frame()
        for cb in list(self.frame_callbacks):
            try:
                cb(raw_1024)
            except Exception:
                pass

    def get_flipper_frame(self) -> bytes:
        """Pack 128x64 1-bit image into Flipper/u8g2 1024-byte page format (vectorized)."""
        arr = np.array(self.image, dtype=np.uint8)
        # Reshape to (8 pages, 8 rows, 128 cols) -> (8, 128, 8)
        pages = arr.reshape(8, 8, 128).transpose(0, 2, 1)
        return np.packbits(pages, axis=2, bitorder="little").tobytes()

    def _flush_fb(self, arr: np.ndarray):
        if self._fb_map is None:
            return
        try:
            buf = np.full((FB_H, FB_W), BG_565, dtype=np.uint16)
            # Subtle border around the scaled Flipper screen
            bx0, by0 = OFF_X - 4, OFF_Y - 4
            bx1, by1 = OFF_X + W * SCALE + 4, OFF_Y + H * SCALE + 4
            buf[by0:by1, bx0:bx1] = DARK_565
            scaled = np.repeat(np.repeat(arr, SCALE, axis=0), SCALE, axis=1)
            buf[OFF_Y:OFF_Y + H * SCALE, OFF_X:OFF_X + W * SCALE] = np.where(
                scaled > 0, ORANGE_565, BG_565
            )
            self._fb_map.seek(0)
            self._fb_map.write(buf.tobytes())
        except Exception as e:
            print(f"[UI] FB write failed: {e}")

    def close(self):
        if self._fb_map is not None:
            self._fb_map.close()
        if self._fb_fd is not None:
            os.close(self._fb_fd)


if __name__ == "__main__":
    ui = FlipperUI()
    try:
        while True:
            ui.render()
            time.sleep(1.0)
    except KeyboardInterrupt:
        ui.close()
