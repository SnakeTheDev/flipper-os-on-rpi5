#!/usr/bin/env python3
"""Render a 128x64 update progress frame on FlipperPi HDMI & IPC via virtual display ('V' / 'v')."""
import socket
import sys
from PIL import Image, ImageDraw, ImageFont

SOCK_PATH = "/tmp/flipperpi.sock"

def send_frame(title: str, subtitle: str, pct: int) -> None:
    img = Image.new("1", (128, 64), 0)
    d = ImageDraw.Draw(img)
    font = ImageFont.load_default()
    d.rectangle([0, 0, 127, 63], outline=1)
    d.rectangle([0, 0, 127, 14], fill=1)
    d.text((6, 2), title[:20], fill=0, font=font)
    d.text((6, 22), subtitle[:20], fill=1, font=font)
    # Progress bar
    d.rectangle([8, 37, 119, 49], outline=1)
    fill_w = max(0, min(108, int(108 * pct / 100)))
    if fill_w > 0:
        d.rectangle([10, 39, 10 + fill_w, 47], fill=1)
    d.text((52, 51), f"{pct}%", fill=1, font=font)

    # Convert 128x64 image to u8g2 vertical-page 1024-byte buffer
    px = img.load()
    buf = bytearray(1024)
    for page in range(8):
        for x in range(128):
            b = 0
            for bit in range(8):
                if px[x, page * 8 + bit]:
                    b |= 1 << bit
            buf[page * 128 + x] = b

    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(1.0)
        s.connect(SOCK_PATH)
        s.sendall(b"V" + bytes(buf))
        s.close()
    except OSError:
        pass

def clear_vdisp() -> None:
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(1.0)
        s.connect(SOCK_PATH)
        s.sendall(b"v")
        s.close()
    except OSError:
        pass

if __name__ == "__main__":
    if len(sys.argv) >= 2 and sys.argv[1] == "clear":
        clear_vdisp()
    elif len(sys.argv) >= 4:
        send_frame(sys.argv[1], sys.argv[2], int(sys.argv[3]))
    else:
        print("Usage: show_update_screen.py <title> <subtitle> <pct> | clear")
        sys.exit(2)
