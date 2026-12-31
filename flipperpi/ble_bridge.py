#!/usr/bin/env python3
"""
Thin BlueZ BLE + Flipper Protobuf RPC bridge for the native C `flipperpi_os` binary.
NO UI rendering happens here: frames come directly from /tmp/flipperpi.sock (real OS),
button presses go directly to the C OS FuriMessageQueue, and storage RPC commands
operate on real POSIX directories (~/flipperpi/sd_root and ~/flipperpi/int_root).
"""
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
from datetime import datetime

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "pb"))

import flipper_pb2
import gui_pb2
import storage_pb2
import system_pb2
from ble_server import FlipperBLEServer

UPDATE_SCRIPT = os.path.join(os.path.expanduser("~"), "flipperpi", "update_firmware.sh")


def parse_update_ref(manifest_host_path: str) -> str:
    """Extract a safe git tag/version from update folder name or manifest metadata.

    IMPORTANT: Never match `Version: 2` in update.fuf — that is the manifest
    *format* version, not the Flipper Zero firmware version!
    """
    parent = os.path.basename(os.path.dirname(manifest_host_path))
    # Official update folders look like: f7-update-1.5.1, f7-update-1.4.2-rc, f7-update-dev
    for pat in (
        r"update-([0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9._-]+)?)$",
        r"([0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9._-]+)?)",
    ):
        m = re.search(pat, parent)
        if m:
            return m.group(1)

    try:
        with open(manifest_host_path, "r", encoding="utf-8", errors="ignore") as f:
            txt = f.read(4096)
        for pat in (
            r"^\s*Info:\s*.*?\b([0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9._-]+)?)\b",
            r"^\s*Target:\s*f\d+.*?\b([0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9._-]+)?)\b",
            r"\b([0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9._-]+)?)\b",
        ):
            m = re.search(pat, txt, re.MULTILINE)
            if m:
                return m.group(1)
    except OSError:
        pass
    return "dev"


FW_INFO_PATH = os.path.join(os.path.expanduser("~"), "flipperpi", "int_root", ".fw_info.json")
FW_REPO_DIR = os.path.join(os.path.expanduser("~"), "flipperpi", "firmware")


def load_device_props() -> dict:
    """Build DEVICE_PROPS dynamically from .fw_info.json and ~/flipperpi/firmware git metadata."""
    fw_version = "0.2.0-native-aarch64"
    fw_branch = "dev"
    fw_commit = "local"
    fw_build_date = datetime.now().strftime("%d-%m-%Y")

    # Live git metadata from ~/flipperpi/firmware (fallback if .fw_info.json is missing)
    if os.path.isdir(os.path.join(FW_REPO_DIR, ".git")):
        try:
            r = subprocess.run(
                ["git", "-C", FW_REPO_DIR, "rev-parse", "--short=8", "HEAD"],
                capture_output=True, text=True, timeout=3, check=False,
            )
            if r.returncode == 0 and r.stdout.strip():
                fw_commit = r.stdout.strip()
        except Exception:
            pass

    # Persisted version written by update_firmware.sh on success
    if os.path.isfile(FW_INFO_PATH):
        try:
            with open(FW_INFO_PATH, "r", encoding="utf-8") as f:
                info = json.load(f)
            if info.get("firmware_version"):
                fw_version = str(info["firmware_version"]).strip()
            if info.get("firmware_branch"):
                fw_branch = str(info["firmware_branch"]).strip()
            if info.get("firmware_commit"):
                fw_commit = str(info["firmware_commit"]).strip()
            if info.get("firmware_build_date"):
                fw_build_date = str(info["firmware_build_date"]).strip()
        except Exception as e:
            print(f"[INFO] Failed to load {FW_INFO_PATH}: {e}")

    return {
        "hardware_model": "Flipper Zero",
        "hardware_ver": "12",
        "hardware_target": "7",
        "hardware_body": "9",
        "hardware_connect": "6",
        "hardware_display": "1",
        "hardware_color": "2",
        "hardware_region": "2",
        "hardware_region_provisioned": "US",
        "hardware_otp_ver": "2",
        "hardware_name": "Pi0",
        "hardware_uid": "5250493500000001",
        "firmware_origin_fork": "Official",
        "firmware_origin_git": "https://github.com/flipperdevices/flipperzero-firmware",
        "firmware_version": fw_version,
        "firmware_branch": fw_branch,
        "firmware_commit": fw_commit,
        "firmware_commit_hash": fw_commit,
        "firmware_build_date": fw_build_date,
        "firmware_target": "7",
        "protobuf_version_major": "0",
        "protobuf_version_minor": "25",
        "format_major": "2",
        "format_minor": "0",
        "firmware_api_major": "80",
        "firmware_api_minor": "0",
    }

SOCK_PATH = "/tmp/flipperpi.sock"
HOME_DIR = os.path.expanduser("~")
EXT_ROOT = os.path.realpath(os.path.join(HOME_DIR, "flipperpi", "sd_root"))
INT_ROOT = os.path.realpath(os.path.join(HOME_DIR, "flipperpi", "int_root"))
os.makedirs(EXT_ROOT, exist_ok=True)
os.makedirs(INT_ROOT, exist_ok=True)


def resolve_storage_path(flipper_path: str):
    """Map Flipper virtual paths (/ext, /any, /int) to sandboxed host paths."""
    p = (flipper_path or "").strip()
    if p == "/ext" or p.startswith("/ext/"):
        root, rel = EXT_ROOT, p[4:].lstrip("/")
    elif p == "/any" or p.startswith("/any/"):
        root, rel = EXT_ROOT, p[4:].lstrip("/")
    elif p == "/int" or p.startswith("/int/"):
        root, rel = INT_ROOT, p[4:].lstrip("/")
    else:
        return None
    full = os.path.realpath(os.path.join(root, rel))
    if full != root and not full.startswith(root + os.sep):
        return None
    return full


def file_md5(path: str) -> str:
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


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


DEVICE_PROPS = load_device_props()


class NativeOSBridge:
    def __init__(self, send_fn):
        self.send_fn = send_fn
        self.sock = None
        self.lock = threading.Lock()
        self.last_frame = bytes(1024)
        self.streaming = False
        self.rx_buf = bytearray()
        self.write_handles = {}  # command_id -> (file handle, host_path, bytes_written)
        self.pending_update_ref = None
        self.update_running = False
        self.update_lock = threading.Lock()
        threading.Thread(target=self._ipc_loop, daemon=True).start()

    def _start_update_async(self, ref: str):
        with self.update_lock:
            if self.update_running:
                print(f"[UPDATE] Already running, ignoring duplicate trigger for ref={ref}")
                return
            self.update_running = True
            self.pending_update_ref = None
        def _worker():
            try:
                if os.path.isfile(UPDATE_SCRIPT):
                    print(f"[UPDATE] Launching {UPDATE_SCRIPT} {ref}")
                    subprocess.run(["bash", UPDATE_SCRIPT, ref], check=False)
                else:
                    print(f"[UPDATE] Warning: {UPDATE_SCRIPT} missing")
            finally:
                with self.update_lock:
                    self.update_running = False
        threading.Thread(target=_worker, daemon=True).start()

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

    def _handle_storage_write(self, req: flipper_pb2.Main, resp: flipper_pb2.Main):
        cid = req.command_id
        wr = req.storage_write_request
        entry = self.write_handles.get(cid)
        if entry is None:
            host = resolve_storage_path(wr.path)
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
                self.send_fn(frame_pb(resp))
                return
            os.makedirs(os.path.dirname(host), exist_ok=True)
            try:
                fh = open(host, "wb")
            except OSError:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INTERNAL
                self.send_fn(frame_pb(resp))
                return
            entry = [fh, wr.path, 0]
            self.write_handles[cid] = entry
            print(f"[RPC] write open id={cid} path={wr.path}")
        if wr.file.data:
            entry[0].write(wr.file.data)
            entry[2] += len(wr.file.data)
        if not req.has_next:
            entry[0].close()
            self.write_handles.pop(cid, None)
            print(f"[RPC] write close id={cid} path={entry[1]} bytes={entry[2]}")
            self.send_fn(frame_pb(resp))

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
            props = load_device_props()
            items = list(props.items())
            for i, (k, v) in enumerate(items):
                r = flipper_pb2.Main()
                r.command_id = req.command_id
                r.command_status = flipper_pb2.OK
                r.has_next = i < len(items) - 1
                r.system_device_info_response.key = k
                r.system_device_info_response.value = v
                self.send_fn(frame_pb(r))
            return

        elif which == "property_get_request":
            props = load_device_props()
            key = (req.property_get_request.key or "").strip()
            print(f"[RPC] property_get key={key!r}")

            def _send_group(entries):
                for i, (gk, gv) in enumerate(entries):
                    r = flipper_pb2.Main()
                    r.command_id = req.command_id
                    r.command_status = flipper_pb2.OK
                    r.has_next = i < len(entries) - 1
                    r.property_get_response.key = gk
                    r.property_get_response.value = gv
                    self.send_fn(frame_pb(r))

            if key == "devinfo":
                devinfo_items = [
                    ("hardware.name", props["hardware_name"]),
                    ("hardware.model", props["hardware_model"]),
                    ("hardware.region.builtin", props["hardware_region"]),
                    ("hardware.region.provisioned", props["hardware_region_provisioned"]),
                    ("hardware.ver", props["hardware_ver"]),
                    ("hardware.otp.ver", props["hardware_otp_ver"]),
                    ("hardware.uid", props["hardware_uid"]),
                    ("hardware.color", props["hardware_color"]),
                    ("firmware.commit.hash", props["firmware_commit"]),
                    ("firmware.branch.name", props["firmware_branch"]),
                    ("firmware.build.date", props["firmware_build_date"]),
                    ("firmware.target", props["firmware_target"]),
                    ("firmware.origin.fork", props["firmware_origin_fork"]),
                    ("firmware.origin.git", props["firmware_origin_git"]),
                    ("firmware.api.major", props["firmware_api_major"]),
                    ("firmware.api.minor", props["firmware_api_minor"]),
                    ("protobuf.version.major", props["protobuf_version_major"]),
                    ("protobuf.version.minor", props["protobuf_version_minor"]),
                    ("format.major", props["format_major"]),
                    ("format.minor", props["format_minor"]),
                    ("radio.stack.major", "1"),
                    ("radio.stack.minor", "20"),
                    ("radio.stack.type", "3"),
                    ("radio.stack.sub", "0"),
                ]
                _send_group(devinfo_items)
                return

            if key == "pwrinfo":
                temp_c = "45"
                try:
                    with open("/sys/class/thermal/thermal_zone0/temp", "r") as tf:
                        temp_c = str(int(tf.read().strip()) // 1000)
                except Exception:
                    pass
                pwrinfo_items = [
                    ("charge.level", "100"),
                    ("charge.state", "charged"),
                    ("battery.voltage", "5000"),
                    ("battery.temp", temp_c),
                    ("battery.health", "100"),
                ]
                _send_group(pwrinfo_items)
                return

            if key == "pwrdebug":
                _send_group([("is_external_power", "1")])
                return

            val = props.get(key)
            if val is None and key.startswith("devinfo."):
                val = props.get(key[8:].replace(".", "_"))
            if val is None:
                val = props.get(key.replace(".", "_"))
            if val is not None:
                resp.property_get_response.key = key
                resp.property_get_response.value = val
            else:
                resp.command_status = flipper_pb2.ERROR_INVALID_PARAMETERS

        elif which == "system_power_info_request":
            resp.system_power_info_response.key = "charge_level"
            resp.system_power_info_response.value = "100"

        elif which == "system_get_datetime_request":
            now = datetime.now()
            dt = resp.system_get_datetime_response.datetime
            dt.hour, dt.minute, dt.second = now.hour, now.minute, now.second
            dt.day, dt.month, dt.year = now.day, now.month, now.year
            dt.weekday = now.isoweekday()

        elif which == "system_protobuf_version_request":
            resp.system_protobuf_version_response.major = 0
            resp.system_protobuf_version_response.minor = 25

        elif which == "system_update_request":
            manifest = (req.system_update_request.update_manifest or "").strip()
            host = resolve_storage_path(manifest)
            if host is None:
                print(f"[UPDATE] Rejected invalid path: {manifest}")
                resp.system_update_response.code = system_pb2.UpdateResponse.ManifestPathInvalid
            elif not os.path.isdir(os.path.dirname(host)):
                print(f"[UPDATE] Rejected missing folder: {manifest}")
                resp.system_update_response.code = system_pb2.UpdateResponse.ManifestFolderNotFound
            elif not os.path.isfile(host):
                print(f"[UPDATE] Rejected missing manifest: {manifest}")
                resp.system_update_response.code = system_pb2.UpdateResponse.ManifestInvalid
            else:
                ref = parse_update_ref(host)
                print(f"[UPDATE] Staged manifest={manifest} -> ref={ref} (waiting for RebootMode.UPDATE)")
                resp.system_update_response.code = system_pb2.UpdateResponse.OK
                self.pending_update_ref = ref

        elif which == "system_reboot_request":
            mode = req.system_reboot_request.mode
            print(f"[RPC] Reboot requested mode={mode}")
            resp.empty.SetInParent()
            self.send_fn(frame_pb(resp))
            def _do_reboot():
                time.sleep(0.4)
                if mode == system_pb2.RebootRequest.UPDATE and self.pending_update_ref:
                    self._start_update_async(self.pending_update_ref)
                    return
                subprocess.run(["sudo", "systemctl", "restart", "flipperpi-os.service"], check=False)
            threading.Thread(target=_do_reboot, daemon=True).start()
            return

        elif which == "system_set_datetime_request":
            resp.empty.SetInParent()

        elif which == "system_play_audiovisual_alert_request":
            print("[RPC] Audiovisual alert (Find My Flipper) -> flashing screen")
            def _flash_alert():
                screen_script = os.path.join(os.path.dirname(__file__), "show_update_screen.py")
                if not os.path.isfile(screen_script):
                    return
                try:
                    for i in range(6):
                        pct = 100 if (i % 2 == 0) else 0
                        subprocess.run(
                            ["python3", screen_script, "FIND MY FLIPPER", "Alert Active!", str(pct)],
                            check=False, timeout=3,
                        )
                        time.sleep(0.45)
                finally:
                    subprocess.run(["python3", screen_script, "clear"], check=False, timeout=3)
            threading.Thread(target=_flash_alert, daemon=True).start()
            resp.empty.SetInParent()

        elif which == "gui_start_screen_stream_request":
            self.streaming = True
            self.send_fn(frame_pb(resp))
            f = flipper_pb2.Main()
            f.gui_screen_frame.data = self.last_frame
            self.send_fn(frame_pb(f))
            return

        elif which == "gui_stop_screen_stream_request":
            self.streaming = False

        elif which == "gui_start_virtual_display_request":
            frame = req.gui_start_virtual_display_request.first_frame.data
            if len(frame) == 1024:
                print("[RPC] start_virtual_display -> rendering 1024B update frame")
                self.send_key(b"V" + frame)
            else:
                print(f"[RPC] start_virtual_display (frame len={len(frame)})")
            resp.empty.SetInParent()

        elif which == "gui_stop_virtual_display_request":
            print("[RPC] stop_virtual_display -> clearing virtual display")
            self.send_key(b"v")
            resp.empty.SetInParent()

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
            host = resolve_storage_path(req.storage_info_request.path or "/ext")
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            else:
                usage = shutil.disk_usage(host)
                resp.storage_info_response.total_space = usage.total
                resp.storage_info_response.free_space = usage.free

        elif which == "storage_list_request":
            lr = req.storage_list_request
            host = resolve_storage_path(lr.path)
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif os.path.isfile(host):
                # Official Android app calls lsWithMd5 on single file paths in UploadToFlipperHelper
                st = os.stat(host)
                f_msg = resp.storage_list_response.file.add()
                f_msg.name = os.path.basename(host)
                f_msg.type = storage_pb2.File.FILE
                f_msg.size = st.st_size
                if lr.include_md5 and (lr.filter_max_size == 0 or st.st_size <= lr.filter_max_size):
                    f_msg.md5sum = file_md5(host)
            elif not os.path.isdir(host):
                resp.command_status = flipper_pb2.ERROR_STORAGE_NOT_EXIST
            else:
                entries = sorted(os.listdir(host))
                for name in entries:
                    full = os.path.join(host, name)
                    try:
                        st = os.stat(full)
                    except OSError:
                        continue
                    f_msg = resp.storage_list_response.file.add()
                    f_msg.name = name
                    if os.path.isdir(full):
                        f_msg.type = storage_pb2.File.DIR
                        f_msg.size = 0
                    else:
                        f_msg.type = storage_pb2.File.FILE
                        f_msg.size = st.st_size
                        if lr.include_md5 and (lr.filter_max_size == 0 or st.st_size <= lr.filter_max_size):
                            f_msg.md5sum = file_md5(full)

        elif which == "storage_stat_request":
            host = resolve_storage_path(req.storage_stat_request.path)
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif not os.path.exists(host):
                resp.command_status = flipper_pb2.ERROR_STORAGE_NOT_EXIST
            else:
                st = os.stat(host)
                fm = resp.storage_stat_response.file
                fm.name = os.path.basename(host)
                if os.path.isdir(host):
                    fm.type = storage_pb2.File.DIR
                    fm.size = 0
                else:
                    fm.type = storage_pb2.File.FILE
                    fm.size = st.st_size

        elif which == "storage_read_request":
            host = resolve_storage_path(req.storage_read_request.path)
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif not os.path.isfile(host):
                resp.command_status = flipper_pb2.ERROR_STORAGE_NOT_EXIST
            else:
                with open(host, "rb") as f:
                    data = f.read()
                if not data:
                    self.send_fn(frame_pb(resp))
                    return
                chunk_size = 512
                for off in range(0, len(data), chunk_size):
                    r = flipper_pb2.Main()
                    r.command_id = req.command_id
                    r.command_status = flipper_pb2.OK
                    r.has_next = (off + chunk_size) < len(data)
                    r.storage_read_response.file.data = data[off:off + chunk_size]
                    self.send_fn(frame_pb(r))
                return

        elif which == "storage_write_request":
            self._handle_storage_write(req, resp)
            return

        elif which == "storage_mkdir_request":
            host = resolve_storage_path(req.storage_mkdir_request.path)
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif os.path.exists(host):
                resp.command_status = flipper_pb2.ERROR_STORAGE_EXIST
            else:
                os.makedirs(host, exist_ok=True)
                resp.empty.SetInParent()

        elif which == "storage_delete_request":
            dr = req.storage_delete_request
            host = resolve_storage_path(dr.path)
            if host is None or host in (EXT_ROOT, INT_ROOT):
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif not os.path.exists(host):
                resp.command_status = flipper_pb2.ERROR_STORAGE_NOT_EXIST
            elif os.path.isdir(host):
                if dr.recursive:
                    shutil.rmtree(host)
                else:
                    try:
                        os.rmdir(host)
                    except OSError:
                        resp.command_status = flipper_pb2.ERROR_STORAGE_DIR_NOT_EMPTY
            else:
                os.unlink(host)
            if resp.command_status == flipper_pb2.OK:
                resp.empty.SetInParent()

        elif which == "storage_rename_request":
            rr = req.storage_rename_request
            src = resolve_storage_path(rr.old_path)
            dst = resolve_storage_path(rr.new_path)
            if src is None or dst is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif not os.path.exists(src):
                resp.command_status = flipper_pb2.ERROR_STORAGE_NOT_EXIST
            else:
                os.rename(src, dst)
                resp.empty.SetInParent()

        elif which == "storage_md5sum_request":
            host = resolve_storage_path(req.storage_md5sum_request.path)
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif not os.path.isfile(host):
                resp.command_status = flipper_pb2.ERROR_STORAGE_NOT_EXIST
            else:
                resp.storage_md5sum_response.md5sum = file_md5(host)

        elif which == "storage_timestamp_request":
            host = resolve_storage_path(req.storage_timestamp_request.path)
            if host is None:
                resp.command_status = flipper_pb2.ERROR_STORAGE_INVALID_NAME
            elif not os.path.exists(host):
                resp.command_status = flipper_pb2.ERROR_STORAGE_NOT_EXIST
            else:
                resp.storage_timestamp_response.timestamp = int(os.stat(host).st_mtime)

        elif which == "stop_session":
            self.streaming = False
            self.send_key(b"v")
            for _, entry in list(self.write_handles.items()):
                try:
                    entry[0].close()
                except OSError:
                    pass
            self.write_handles.clear()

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
