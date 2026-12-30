#!/usr/bin/env python3
"""
Thin BlueZ BLE + Flipper Protobuf RPC bridge for the native C `flipperpi_os` binary.
NO UI rendering happens here: frames come directly from /tmp/flipperpi.sock (real u8g2),
and button presses are forwarded directly to the C OS FuriMessageQueue.
"""
import os
import socket
import sys
import threading
import time
from datetime import datetime

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "pb"))

import flipper_pb2
import gui_pb2
from ble_server import FlipperBLEServer

SOCK_PATH = "/tmp/flipperpi.sock"


def encode_varint(n: int) -> bytes:
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            break
    return bytes(out)


def frame_pb(msg: flipper_pb2.Main) -> bytes:
    data = msg.SerializeToString()
    return encode_varint(len(data)) + data


class NativeOSBridge:
    def __init__(self, send_fn):
        self.send_fn = send_fn
        self.sock = None
        self.lock = threading.Lock()
        self.last_frame = bytes(1024)
        self.streaming = False
        self.rx_buf = bytearray()
        threading.Thread(target=self._ipc_loop, daemon=True).start()

    def _ipc_loop(self):
        while True:
            try:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.connect(SOCK_PATH)
                with self.lock:
                    self.sock = s
                print("[BRIDGE] Connected to native flipperpi_os IPC")
                while True:
                    buf = bytearray()
                    while len(buf) < 1024:
                        chunk = s.recv(1024 - len(buf))
                        if not chunk:
                            raise ConnectionError("IPC closed")
                        buf.extend(chunk)
                    frame = bytes(buf)
                    self.last_frame = frame
                    if self.streaming:
                        resp = flipper_pb2.Main()
                        resp.gui_screen_frame.data = frame
                        self.send_fn(frame_pb(resp))
            except Exception as e:
                print(f"[BRIDGE] IPC retry: {e}")
                with self.lock:
                    self.sock = None
                time.sleep(1.0)

    def send_key(self, code: bytes):
        with self.lock:
            if self.sock:
                try:
                    self.sock.sendall(code)
                except Exception:
                    pass

    def feed(self, data: bytes):
        self.rx_buf.extend(data)
        while self.rx_buf:
            length = 0
            shift = 0
            idx = 0
            complete = False
            while idx < len(self.rx_buf):
                b = self.rx_buf[idx]
                idx += 1
                length |= (b & 0x7F) << shift
                if not (b & 0x80):
                    complete = True
                    break
                shift += 7
            if not complete or len(self.rx_buf) < idx + length:
                break
            payload = bytes(self.rx_buf[idx:idx + length])
            del self.rx_buf[:idx + length]
            self._handle_msg(payload)

    def _handle_msg(self, payload: bytes):
        req = flipper_pb2.Main()
        try:
            req.ParseFromString(payload)
        except Exception as e:
            print(f"[RPC] Decode error: {e}")
            return

        which = req.WhichOneof("content")
        print(f"[RPC] id={req.command_id} cmd={which}")

        resp = flipper_pb2.Main()
        resp.command_id = req.command_id
        resp.command_status = flipper_pb2.OK

        if which == "system_ping_request":
            resp.system_ping_response.data = req.system_ping_request.data

        elif which == "system_device_info_request":
            kv = {
                "hardware_model": "Flipper Zero",
                "hardware_ver": "12",
                "hardware_target": "7",
                "hardware_body": "9",
                "hardware_connect": "6",
                "hardware_display": "1",
                "hardware_color": "2",
                "hardware_region": "2",
                "hardware_name": "Pi0",
                "firmware_origin_fork": "FlipperPi",
                "firmware_origin_git": "local",
                "firmware_version": "0.1.0-u8g2-aarch64",
                "firmware_build_date": "30-12-2026",
                "protobuf_version_major": "0",
                "protobuf_version_minor": "25",
            }
            items = list(kv.items())
            for i, (k, v) in enumerate(items):
                r = flipper_pb2.Main()
                r.command_id = req.command_id
                r.command_status = flipper_pb2.OK
                r.has_next = i < len(items) - 1
                r.system_device_info_response.key = k
                r.system_device_info_response.value = v
                self.send_fn(frame_pb(r))
            return

        elif which == "system_power_info_request":
            resp.system_power_info_response.key = "charge_level"
            resp.system_power_info_response.value = "100"

        elif which == "system_get_datetime_request":
            now = datetime.now()
            dt = resp.system_get_datetime_response.datetime
            dt.hour, dt.minute, dt.second = now.hour, now.minute, now.second
            dt.day, dt.month, dt.year = now.day, now.month, now.year
            dt.weekday = now.isoweekday()

        elif which == "gui_start_screen_stream_request":
            self.streaming = True
            self.send_fn(frame_pb(resp))
            f = flipper_pb2.Main()
            f.gui_screen_frame.data = self.last_frame
            self.send_fn(frame_pb(f))
            return

        elif which == "gui_stop_screen_stream_request":
            self.streaming = False

        elif which == "gui_send_input_event_request":
            ev = req.gui_send_input_event_request
            key_map = {
                gui_pb2.UP: b"U",
                gui_pb2.DOWN: b"D",
                gui_pb2.LEFT: b"L",
                gui_pb2.RIGHT: b"R",
                gui_pb2.OK: b"O",
                gui_pb2.BACK: b"B",
            }
            if ev.type == gui_pb2.PRESS:
                code = key_map.get(ev.key)
                if code:
                    self.send_key(code)

        elif which == "storage_info_request":
            resp.storage_info_response.total_space = 32 * 1024 * 1024 * 1024
            resp.storage_info_response.free_space = 24 * 1024 * 1024 * 1024

        elif which == "stop_session":
            self.streaming = False

        else:
            resp.command_status = flipper_pb2.ERROR_NOT_IMPLEMENTED

        self.send_fn(frame_pb(resp))


def main():
    ble_holder = {}

    def send_tx(raw: bytes):
        ble = ble_holder.get("ble")
        if ble:
            ble.tx_char.send_data(raw)

    bridge = NativeOSBridge(send_tx)
    ble = FlipperBLEServer(
        local_name="Flipper Pi0",
        on_rx=bridge.feed,
        on_rpc_status=lambda active: print(f"[BRIDGE] RPC active={active}"),
    )
    ble_holder["ble"] = ble
    ble.start()


if __name__ == "__main__":
    main()
