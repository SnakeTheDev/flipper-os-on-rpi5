#!/usr/bin/env python3
"""
Lightweight web remote viewer for FlipperPi OS (http://<pi-ip>:8080).
Reads the exact 1024-byte u8g2 framebuffer from /tmp/flipperpi.sock and sends button clicks.
"""
import io
import socket
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from PIL import Image

SOCK_PATH = "/tmp/flipperpi.sock"
latest_frame = bytearray(1024)
ipc_sock = None
lock = threading.Lock()

HTML = """<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Flipper Pi0 Remote</title>
<style>
  body { background:#111; color:#ff8200; font-family:monospace; text-align:center; margin:20px; }
  img { width:min(92vw,768px); image-rendering:pixelated; border:4px solid #333; background:#000; }
  .pad { display:grid; grid-template-columns:repeat(3,72px); gap:8px; justify-content:center; margin-top:16px; }
  button { background:#222; color:#ff8200; border:2px solid #ff8200; border-radius:8px; font-size:16px; padding:14px 0; cursor:pointer; }
  button:active { background:#ff8200; color:#000; }
</style>
</head>
<body>
  <h2>Flipper Pi0 (u8g2)</h2>
  <img id="scr" src="/frame.png" />
  <div class="pad">
    <div></div><button onclick="k('U')">▲</button><div></div>
    <button onclick="k('L')">◀</button><button onclick="k('O')">OK</button><button onclick="k('R')">▶</button>
    <button onclick="k('B')">BACK</button><button onclick="k('D')">▼</button><div></div>
  </div>
  <script>
    function k(c){ fetch('/key?c='+c); }
    setInterval(()=>{ document.getElementById('scr').src='/frame.png?t='+Date.now(); }, 250);
  </script>
</body>
</html>"""


def u8g2_to_png(buf: bytes) -> bytes:
    # Real Flipper Zero LCD polarity: black pixels on orange backlight
    img = Image.new("RGB", (128, 64), (255, 130, 0))
    px = img.load()
    for page in range(8):
        for x in range(128):
            b = buf[page * 128 + x]
            for bit in range(8):
                if (b >> bit) & 1:
                    px[x, page * 8 + bit] = (0, 0, 0)
    out = io.BytesIO()
    img.resize((512, 256), Image.NEAREST).save(out, format="PNG")
    return out.getvalue()


def ipc_reader():
    global ipc_sock
    while True:
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.connect(SOCK_PATH)
            with lock:
                ipc_sock = s
            while True:
                buf = bytearray()
                while len(buf) < 1024:
                    chunk = s.recv(1024 - len(buf))
                    if not chunk:
                        raise ConnectionError("closed")
                    buf.extend(chunk)
                with lock:
                    latest_frame[:] = buf
        except Exception:
            with lock:
                ipc_sock = None
            time.sleep(1.0)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path.startswith("/frame.png"):
            with lock:
                data = bytes(latest_frame)
            png = u8g2_to_png(data)
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(png)
        elif self.path.startswith("/key?c="):
            c = self.path.split("c=")[1][:1].encode()
            with lock:
                if ipc_sock and c in (b"U", b"D", b"L", b"R", b"O", b"B"):
                    try:
                        ipc_sock.sendall(c)
                    except Exception:
                        pass
            self.send_response(204)
            self.end_headers()
        else:
            body = HTML.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.end_headers()
            self.wfile.write(body)


if __name__ == "__main__":
    threading.Thread(target=ipc_reader, daemon=True).start()
    print("[WEB] Serving Flipper Pi0 Remote on http://0.0.0.0:8080")
    ThreadingHTTPServer(("0.0.0.0", 8080), Handler).serve_forever()
