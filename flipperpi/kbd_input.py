#!/usr/bin/env python3
"""
USB keyboard input daemon (evdev) -> /tmp/flipperpi.sock (native flipperpi_real_os).
Monitors ALL keyboard input devices simultaneously (skips vc4-hdmi CEC / power button),
supports hot-plugging, and maps Arrow keys, Enter/Space=OK, Backspace/Esc=BACK.
"""
import selectors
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

SKIP_NAMES = ("vc4-hdmi", "pwr_button", "power button")


def is_real_keyboard(dev: evdev.InputDevice) -> bool:
    name_l = (dev.name or "").lower()
    if any(s in name_l for s in SKIP_NAMES):
        return False
    caps = dev.capabilities().get(evdev.ecodes.EV_KEY, [])
    return (
        evdev.ecodes.KEY_UP in caps
        and evdev.ecodes.KEY_DOWN in caps
        and evdev.ecodes.KEY_ENTER in caps
        and evdev.ecodes.KEY_BACKSPACE in caps
    )


def connect_ipc():
    while True:
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.connect(SOCK_PATH)
            s.setblocking(False)
            print("[KBD] Connected to /tmp/flipperpi.sock")
            return s
        except OSError:
            time.sleep(1.0)


def main():
    sel = selectors.DefaultSelector()
    attached = {}  # path -> InputDevice
    sock = connect_ipc()
    last_scan = 0.0

    while True:
        # Drain incoming framebuffer pushes so ipc_bridge never drops our socket
        try:
            while True:
                chunk = sock.recv(8192)
                if not chunk:
                    raise OSError("IPC EOF")
        except BlockingIOError:
            pass
        except OSError:
            try:
                sock.close()
            except OSError:
                pass
            sock = connect_ipc()

        now = time.monotonic()
        if now - last_scan >= 2.0:
            last_scan = now
            for path in evdev.list_devices():
                if path in attached:
                    continue
                try:
                    dev = evdev.InputDevice(path)
                    if is_real_keyboard(dev):
                        sel.register(dev, selectors.EVENT_READ, data=dev)
                        attached[path] = dev
                        print(f"[KBD] Attached to {dev.name} ({path})")
                    else:
                        dev.close()
                except Exception:
                    continue

        events = sel.select(timeout=0.5)
        for key, _ in events:
            dev = key.data
            try:
                for event in dev.read():
                    if event.type == evdev.ecodes.EV_KEY and event.value == 1:
                        code = KEY_MAP.get(event.code)
                        if code:
                            try:
                                sock.sendall(code)
                            except OSError:
                                try:
                                    sock.close()
                                except OSError:
                                    pass
                                sock = connect_ipc()
                                sock.sendall(code)
            except OSError:
                print(f"[KBD] Detached {dev.name} ({dev.path})")
                try:
                    sel.unregister(dev)
                except Exception:
                    pass
                attached.pop(dev.path, None)
                try:
                    dev.close()
                except Exception:
                    pass


if __name__ == "__main__":
    main()
