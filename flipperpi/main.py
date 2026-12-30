#!/usr/bin/env python3
"""
FlipperPi OS v0.1 main daemon.
Combines:
  - 128x64 Flipper UI rendered directly to HDMI (/dev/fb0)
  - USB keyboard input (arrows, Enter=OK, Backspace/Esc=BACK)
  - BlueZ BLE GATT Serial Profile + Flipper protobuf RPC server
"""
import os
import sys
import threading
import time
from datetime import datetime

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "pb"))

import flipper_pb2
import system_pb2
import gui_pb2
import storage_pb2

from fb_display import FlipperUI
from ble_server import FlipperBLEServer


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


class FlipperRPCHandler:
    def __init__(self, ui: FlipperUI, send_fn):
        self.ui = ui
        self.send_fn = send_fn
        self.rx_buf = bytearray()
        self.streaming = False
        self.last_frame = None
        self.ui.add_frame_callback(self._on_frame)

    def _on_frame(self, raw_1024: bytes):
        if not self.streaming:
            return
        if raw_1024 == self.last_frame:
            return
        self.last_frame = raw_1024
        resp = flipper_pb2.Main()
        resp.gui_screen_frame.data = raw_1024
        self.send_fn(frame_pb(resp))

    def feed(self, data: bytes):
        self.rx_buf.extend(data)
        while self.rx_buf:
            # Decode length-delimited varint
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
                "firmware_version": "0.1.0-rpi5",
                "firmware_build_date": "29-12-2026",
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
            r = flipper_pb2.Main()
            r.command_id = req.command_id
            r.command_status = flipper_pb2.OK
            r.system_power_info_response.key = "charge_level"
            r.system_power_info_response.value = "100"
            self.send_fn(frame_pb(r))
            return

        elif which == "system_get_datetime_request":
            now = datetime.now()
            dt = resp.system_get_datetime_response.datetime
            dt.hour, dt.minute, dt.second = now.hour, now.minute, now.second
            dt.day, dt.month, dt.year = now.day, now.month, now.year
            dt.weekday = now.isoweekday()

        elif which == "gui_start_screen_stream_request":
            self.streaming = True
            self.last_frame = None
            self.send_fn(frame_pb(resp))
            # Immediately push current frame
            self._on_frame(self.ui.get_flipper_frame())
            return

        elif which == "gui_stop_screen_stream_request":
            self.streaming = False
            self.last_frame = None

        elif which == "gui_send_input_event_request":
            ev = req.gui_send_input_event_request
            key_map = {
                gui_pb2.UP: "UP",
                gui_pb2.DOWN: "DOWN",
                gui_pb2.LEFT: "LEFT",
                gui_pb2.RIGHT: "RIGHT",
                gui_pb2.OK: "OK",
                gui_pb2.BACK: "BACK",
            }
            if ev.type == gui_pb2.PRESS:
                k = key_map.get(ev.key)
                if k:
                    self.ui.handle_key(k)

        elif which == "storage_info_request":
            resp.storage_info_response.total_space = 32 * 1024 * 1024 * 1024
            resp.storage_info_response.free_space = 24 * 1024 * 1024 * 1024

        elif which == "stop_session":
            self.streaming = False

        else:
            resp.command_status = flipper_pb2.ERROR_NOT_IMPLEMENTED

        self.send_fn(frame_pb(resp))


def ui_loop(ui: FlipperUI):
    while True:
        ui.render()
        time.sleep(1.0)


def main():
    ui = FlipperUI(device_name="Flipper Pi0", enable_fb=True)
    ui.render()

    ble_holder = {}

    def send_tx(raw: bytes):
        ble = ble_holder.get("ble")
        if ble:
            ble.tx_char.send_data(raw)

    rpc = FlipperRPCHandler(ui, send_tx)

    def on_rx(data: bytes):
        ui.bt_connected = True
        rpc.feed(data)

    def on_rpc_status(active: bool):
        ui.bt_connected = True
        ui.rpc_active = active
        ui.render()

    ble = FlipperBLEServer(
        local_name="Flipper Pi0",
        on_rx=on_rx,
        on_rpc_status=on_rpc_status,
    )
    ble_holder["ble"] = ble

    threading.Thread(target=ui_loop, args=(ui,), daemon=True).start()
    try:
        ble.start()
    except KeyboardInterrupt:
        ui.close()


if __name__ == "__main__":
    main()
