#!/usr/bin/env python3
"""
USB keyboard input daemon (evdev) -> /tmp/flipperpi.sock (native flipperpi_os).
Maps Arrow keys, Enter=OK, Backspace/Esc=BACK.
"""
import socket
import time
import evdev

SOCK_PATH = "/tmp/flipperpi.sock"
KEY_MAP = {
    evdev.ecodes.KEY_UP: b"U",
    evdev.ecodes.KEY_DOWN: b"D",
    evdev.ecodes.KEY_LEFT: b"L",
    evdev.ecodes.KEY_RIGHT: b"R",
    evdev.ecodes.KEY_ENTER: b"O",
    evdev.ecodes.KEY_KPENTER: b"O",
    evdev.ecodes.KEY_SPACE: b"O",
    evdev.ecodes.KEY_BACKSPACE: b"B",
    evdev.ecodes.KEY_ESC: b"B",
}


def find_keyboard():
    for path in evdev.list_devices():
        try:
            dev = evdev.InputDevice(path)
            caps = dev.capabilities().get(evdev.ecodes.EV_KEY, [])
            if evdev.ecodes.KEY_UP in caps and evdev.ecodes.KEY_ENTER in caps:
                return dev
        except Exception:
            continue
    return None


def main():
    while True:
        dev = find_keyboard()
        if not dev:
            time.sleep(2.0)
            continue
        print(f"[KBD] Attached to {dev.name} ({dev.path})")
        try:
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.connect(SOCK_PATH)
            for event in dev.read_loop():
                if event.type == evdev.ecodes.EV_KEY and event.value == 1:
                    code = KEY_MAP.get(event.code)
                    if code:
                        sock.sendall(code)
        except Exception as e:
            print(f"[KBD] Retry: {e}")
            time.sleep(1.0)


if __name__ == "__main__":
    main()
