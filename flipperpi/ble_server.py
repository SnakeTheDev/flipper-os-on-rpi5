#!/usr/bin/env python3
"""
FlipperPi BLE GATT Server (BlueZ D-Bus)
Emulates Flipper Zero's Serial Profile + Device Info Service so the
Flipper Zero Android app discovers and connects to the Raspberry Pi 5.
"""
import dbus
import dbus.exceptions
import dbus.mainloop.glib
import dbus.service
import struct
import threading
from gi.repository import GLib

BLUEZ_SERVICE_NAME = "org.bluez"
GATT_MANAGER_IFACE = "org.bluez.GattManager1"
LE_ADV_MANAGER_IFACE = "org.bluez.LEAdvertisingManager1"
AGENT_MANAGER_IFACE = "org.bluez.AgentManager1"
AGENT_IFACE = "org.bluez.Agent1"
DBUS_OM_IFACE = "org.freedesktop.DBus.ObjectManager"
DBUS_PROP_IFACE = "org.freedesktop.DBus.Properties"
GATT_SERVICE_IFACE = "org.bluez.GattService1"
GATT_CHRC_IFACE = "org.bluez.GattCharacteristic1"
LE_ADVERTISEMENT_IFACE = "org.bluez.LEAdvertisement1"

# Exact Flipper Zero UUIDs (converted from STM32 little-endian arrays in serial_service_uuid.inc)
SERIAL_SVC_UUID = "8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000"
SERIAL_TX_UUID = "19ed82ae-ed21-4c9d-4145-228e61fe0000"
SERIAL_RX_UUID = "19ed82ae-ed21-4c9d-4145-228e62fe0000"
SERIAL_FLOW_UUID = "19ed82ae-ed21-4c9d-4145-228e63fe0000"
SERIAL_RPC_UUID = "19ed82ae-ed21-4c9d-4145-228e64fe0000"

DEV_INFO_SVC_UUID = "0000180a-0000-1000-8000-00805f9b34fb"
MFG_NAME_UUID = "00002a29-0000-1000-8000-00805f9b34fb"
SERIAL_NUM_UUID = "00002a25-0000-1000-8000-00805f9b34fb"
FW_REV_UUID = "00002a26-0000-1000-8000-00805f9b34fb"
SW_REV_UUID = "00002a28-0000-1000-8000-00805f9b34fb"
RPC_VER_UUID = "03f6666d-ae5e-47c8-8e1a-5d873eb5a933"

BATTERY_SVC_UUID = "0000180f-0000-1000-8000-00805f9b34fb"
BATTERY_LEVEL_UUID = "00002a19-0000-1000-8000-00805f9b34fb"
BATTERY_POWER_STATE_UUID = "00002a1a-0000-1000-8000-00805f9b34fb"

# Flipper Zero advertised 16-bit UUID: 0x3080 | hw_color (0x02 = White)
ADV_SVC_UUID_16 = "3082"

FLOW_BUFF_SIZE = 1024


class InvalidArgsException(dbus.exceptions.DBusException):
    _dbus_error_name = "org.freedesktop.DBus.Error.InvalidArgs"


class NotSupportedException(dbus.exceptions.DBusException):
    _dbus_error_name = "org.bluez.Error.NotSupported"


class Application(dbus.service.Object):
    def __init__(self, bus):
        self.path = "/"
        self.services = []
        super().__init__(bus, self.path)

    def get_path(self):
        return dbus.ObjectPath(self.path)

    def add_service(self, service):
        self.services.append(service)

    @dbus.service.method(DBUS_OM_IFACE, out_signature="a{oa{sa{sv}}}")
    def GetManagedObjects(self):
        response = {}
        for service in self.services:
            response[service.get_path()] = service.get_properties()
            print(f"[BLE] Exporting svc {service.uuid} ({service.path})")
            for chrc in service.characteristics:
                response[chrc.get_path()] = chrc.get_properties()
                print(f"[BLE]   char {chrc.uuid} ({chrc.path})")
        return response


class Service(dbus.service.Object):
    PATH_BASE = "/org/flipperpi/service"

    def __init__(self, bus, index, uuid, primary=True):
        self.path = self.PATH_BASE + str(index)
        self.bus = bus
        self.uuid = uuid
        self.primary = primary
        self.characteristics = []
        super().__init__(bus, self.path)

    def get_properties(self):
        return {
            GATT_SERVICE_IFACE: {
                "UUID": self.uuid,
                "Primary": self.primary,
                "Characteristics": dbus.Array(
                    [c.get_path() for c in self.characteristics], signature="o"
                ),
            }
        }

    def get_path(self):
        return dbus.ObjectPath(self.path)

    def add_characteristic(self, chrc):
        self.characteristics.append(chrc)


class Characteristic(dbus.service.Object):
    def __init__(self, bus, index, uuid, flags, service):
        self.path = service.path + "/char" + str(index)
        self.bus = bus
        self.uuid = uuid
        self.service = service
        self.flags = flags
        super().__init__(bus, self.path)

    def get_properties(self):
        return {
            GATT_CHRC_IFACE: {
                "Service": self.service.get_path(),
                "UUID": self.uuid,
                "Flags": self.flags,
            }
        }

    def get_path(self):
        return dbus.ObjectPath(self.path)

    @dbus.service.method(DBUS_PROP_IFACE, in_signature="s", out_signature="a{sv}")
    def GetAll(self, interface):
        if interface != GATT_CHRC_IFACE:
            raise InvalidArgsException()
        return self.get_properties()[GATT_CHRC_IFACE]

    @dbus.service.method(GATT_CHRC_IFACE, in_signature="a{sv}", out_signature="ay")
    def ReadValue(self, options):
        raise NotSupportedException()

    @dbus.service.method(GATT_CHRC_IFACE, in_signature="aya{sv}")
    def WriteValue(self, value, options):
        raise NotSupportedException()

    @dbus.service.method(GATT_CHRC_IFACE)
    def StartNotify(self):
        raise NotSupportedException()

    @dbus.service.method(GATT_CHRC_IFACE)
    def StopNotify(self):
        raise NotSupportedException()

    @dbus.service.signal(DBUS_PROP_IFACE, signature="sa{sv}as")
    def PropertiesChanged(self, interface, changed, invalidated):
        pass


class StaticReadChar(Characteristic):
    def __init__(self, bus, index, uuid, service, text_value):
        super().__init__(bus, index, uuid, ["read"], service)
        self.value = text_value.encode("utf-8") if isinstance(text_value, str) else bytes(text_value)

    def ReadValue(self, options):
        print(f"[BLE] ReadValue {self.uuid} -> {self.value!r}")
        return dbus.Array([dbus.Byte(b) for b in self.value], signature="y")


class SerialTxChar(Characteristic):
    def __init__(self, bus, index, service):
        super().__init__(bus, index, SERIAL_TX_UUID, ["read", "indicate"], service)
        self.notifying = False
        self.last_value = b""

    def ReadValue(self, options):
        return dbus.Array([dbus.Byte(b) for b in self.last_value], signature="y")

    def StartNotify(self):
        self.notifying = True
        print("[BLE] TX indicate enabled")

    def StopNotify(self):
        self.notifying = False
        print("[BLE] TX indicate disabled")

    def send_data(self, data: bytes):
        self.last_value = data
        if not self.notifying:
            return
        # Chunk to 500 bytes max per BLE indication
        for i in range(0, len(data), 500):
            chunk = data[i:i + 500]
            arr = dbus.Array([dbus.Byte(b) for b in chunk], signature="y")
            GLib.idle_add(
                self.PropertiesChanged, GATT_CHRC_IFACE, {"Value": arr}, []
            )


class SerialRxChar(Characteristic):
    def __init__(self, bus, index, service, on_rx, on_after_rx=None):
        super().__init__(
            bus, index, SERIAL_RX_UUID, ["read", "write", "write-without-response"], service
        )
        self.on_rx = on_rx
        self.on_after_rx = on_after_rx

    def ReadValue(self, options):
        return dbus.Array([], signature="y")

    def WriteValue(self, value, options):
        data = bytes(value)
        if self.on_rx:
            self.on_rx(data)
        if self.on_after_rx:
            self.on_after_rx()


class SerialFlowChar(Characteristic):
    def __init__(self, bus, index, service):
        super().__init__(bus, index, SERIAL_FLOW_UUID, ["read", "notify"], service)
        self.notifying = False
        self.buff_size = FLOW_BUFF_SIZE

    def _bytes(self):
        # Flipper sends buff_size big-endian (reversed uint32)
        return struct.pack(">I", self.buff_size)

    def ReadValue(self, options):
        return dbus.Array([dbus.Byte(b) for b in self._bytes()], signature="y")

    def StartNotify(self):
        self.notifying = True
        self.notify_free()

    def StopNotify(self):
        self.notifying = False

    def notify_free(self):
        if self.notifying:
            arr = dbus.Array([dbus.Byte(b) for b in self._bytes()], signature="y")
            GLib.idle_add(
                self.PropertiesChanged, GATT_CHRC_IFACE, {"Value": arr}, []
            )


class SerialRpcStatusChar(Characteristic):
    def __init__(self, bus, index, service, on_status):
        super().__init__(bus, index, SERIAL_RPC_UUID, ["read", "write", "notify"], service)
        self.active = 0
        self.notifying = False
        self.on_status = on_status

    def ReadValue(self, options):
        return dbus.Array([dbus.Byte(b) for b in struct.pack("<I", self.active)], signature="y")

    def WriteValue(self, value, options):
        if value:
            self.active = 1 if value[0] else 0
            print(f"[BLE] RPC status set to {self.active}")
            if self.on_status:
                self.on_status(bool(self.active))

    def StartNotify(self):
        self.notifying = True

    def StopNotify(self):
        self.notifying = False

    def set_active(self, active: bool):
        self.active = 1 if active else 0
        if self.notifying:
            arr = dbus.Array([dbus.Byte(b) for b in struct.pack("<I", self.active)], signature="y")
            GLib.idle_add(
                self.PropertiesChanged, GATT_CHRC_IFACE, {"Value": arr}, []
            )


class FlipperAdvertisement(dbus.service.Object):
    PATH = "/org/flipperpi/adv0"

    def __init__(self, bus, local_name="Flipper Pi0"):
        self.bus = bus
        self.local_name = local_name
        super().__init__(bus, self.PATH)

    def get_properties(self):
        return {
            LE_ADVERTISEMENT_IFACE: {
                "Type": "peripheral",
                "ServiceUUIDs": dbus.Array([ADV_SVC_UUID_16], signature="s"),
                "LocalName": self.local_name,
                "Appearance": dbus.UInt16(0x8600),
                "Includes": dbus.Array(["tx-power"], signature="s"),
            }
        }

    def get_path(self):
        return dbus.ObjectPath(self.PATH)

    @dbus.service.method(DBUS_PROP_IFACE, in_signature="s", out_signature="a{sv}")
    def GetAll(self, interface):
        if interface != LE_ADVERTISEMENT_IFACE:
            raise InvalidArgsException()
        return self.get_properties()[LE_ADVERTISEMENT_IFACE]

    @dbus.service.method(LE_ADVERTISEMENT_IFACE, in_signature="", out_signature="")
    def Release(self):
        print("[BLE] Advertisement released")


def find_adapter(bus):
    remote_om = dbus.Interface(bus.get_object(BLUEZ_SERVICE_NAME, "/"), DBUS_OM_IFACE)
    objects = remote_om.GetManagedObjects()
    for o, props in objects.items():
        if GATT_MANAGER_IFACE in props and LE_ADV_MANAGER_IFACE in props:
            return o
    return None


class FlipperPairingAgent(dbus.service.Object):
    PATH = "/org/flipperpi/agent"

    def __init__(self, bus):
        super().__init__(bus, self.PATH)

    @dbus.service.method(AGENT_IFACE, in_signature="", out_signature="")
    def Release(self):
        print("[BLE] Agent released")

    @dbus.service.method(AGENT_IFACE, in_signature="os", out_signature="")
    def AuthorizeService(self, device, uuid):
        print(f"[BLE] AuthorizeService {device} {uuid}")

    @dbus.service.method(AGENT_IFACE, in_signature="o", out_signature="s")
    def RequestPinCode(self, device):
        print(f"[BLE] RequestPinCode {device}")
        return "000000"

    @dbus.service.method(AGENT_IFACE, in_signature="o", out_signature="u")
    def RequestPasskey(self, device):
        print(f"[BLE] RequestPasskey {device}")
        return dbus.UInt32(0)

    @dbus.service.method(AGENT_IFACE, in_signature="ouq", out_signature="")
    def DisplayPasskey(self, device, passkey, entered):
        print(f"[BLE] DisplayPasskey {device} {passkey:06d}")

    @dbus.service.method(AGENT_IFACE, in_signature="os", out_signature="")
    def DisplayPinCode(self, device, pincode):
        print(f"[BLE] DisplayPinCode {device} {pincode}")

    @dbus.service.method(AGENT_IFACE, in_signature="ou", out_signature="")
    def RequestConfirmation(self, device, passkey):
        print(f"[BLE] Auto-confirming pairing {device} passkey={passkey:06d}")

    @dbus.service.method(AGENT_IFACE, in_signature="o", out_signature="")
    def RequestAuthorization(self, device):
        print(f"[BLE] Auto-authorizing {device}")

    @dbus.service.method(AGENT_IFACE, in_signature="", out_signature="")
    def Cancel(self):
        print("[BLE] Pairing cancelled")


class FlipperBLEServer:
    def __init__(self, local_name="Flipper Pi0", on_rx=None, on_rpc_status=None):
        dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
        self.bus = dbus.SystemBus()
        self.adapter = find_adapter(self.bus)
        if not self.adapter:
            raise RuntimeError("No BLE adapter found")

        self.app = Application(self.bus)

        # Device Information Service
        def _load_sw_rev():
            import json as _json, os as _os, subprocess as _sp
            from datetime import datetime as _dt
            info_path = _os.path.join(_os.path.expanduser("~"), "flipperpi", "int_root", ".fw_info.json")
            fw_dir = _os.path.join(_os.path.expanduser("~"), "flipperpi", "firmware")
            commit, ver, bdate = "7185455f", "dev", _dt.now().strftime("%d-%m-%Y")
            if _os.path.isdir(_os.path.join(fw_dir, ".git")):
                try:
                    r = _sp.run(["git", "-C", fw_dir, "rev-parse", "--short=8", "HEAD"],
                                capture_output=True, text=True, timeout=3, check=False)
                    if r.returncode == 0 and r.stdout.strip():
                        commit = r.stdout.strip()
                except Exception:
                    pass
            if _os.path.isfile(info_path):
                try:
                    with open(info_path, "r", encoding="utf-8") as _f:
                        d = _json.load(_f)
                    commit = str(d.get("firmware_commit") or commit).strip()
                    ver = str(d.get("firmware_version") or ver).strip()
                    bdate = str(d.get("firmware_build_date") or bdate).strip()
                except Exception as _e:
                    print(f"[BLE] Warning: failed to read {info_path}: {_e}")
            # Exact 4-part Flipper Zero format parsed by FirmwareVersionBuilderApiImpl:
            # "<commit_hash> <version_or_branch> <target> <build_date>"
            return f"{commit} {ver} 0 {bdate}"

        sw_rev = _load_sw_rev()
        print(f"[BLE] SW_REV ({SW_REV_UUID}) = '{sw_rev}'")
        dev_svc = Service(self.bus, 0, DEV_INFO_SVC_UUID, True)
        dev_svc.add_characteristic(StaticReadChar(self.bus, 0, MFG_NAME_UUID, dev_svc, "Flipper Devices Inc."))
        dev_svc.add_characteristic(StaticReadChar(self.bus, 1, SERIAL_NUM_UUID, dev_svc, "1.0"))
        dev_svc.add_characteristic(StaticReadChar(self.bus, 2, FW_REV_UUID, dev_svc, "7"))
        dev_svc.add_characteristic(StaticReadChar(self.bus, 3, SW_REV_UUID, dev_svc, sw_rev))
        dev_svc.add_characteristic(StaticReadChar(self.bus, 4, RPC_VER_UUID, dev_svc, "0.25"))
        self.app.add_service(dev_svc)

        # Battery Service
        bat_svc = Service(self.bus, 2, BATTERY_SVC_UUID, True)
        bat_svc.add_characteristic(StaticReadChar(self.bus, 0, BATTERY_LEVEL_UUID, bat_svc, b"\x64"))
        bat_svc.add_characteristic(StaticReadChar(self.bus, 1, BATTERY_POWER_STATE_UUID, bat_svc, b"\x03"))
        self.app.add_service(bat_svc)

        # Serial Service (RPC transport)
        ser_svc = Service(self.bus, 1, SERIAL_SVC_UUID, True)
        self.tx_char = SerialTxChar(self.bus, 0, ser_svc)
        self.flow_char = SerialFlowChar(self.bus, 2, ser_svc)
        self.rx_char = SerialRxChar(self.bus, 1, ser_svc, on_rx, on_after_rx=self.flow_char.notify_free)
        self.rpc_char = SerialRpcStatusChar(self.bus, 3, ser_svc, on_rpc_status)
        ser_svc.add_characteristic(self.tx_char)
        ser_svc.add_characteristic(self.rx_char)
        ser_svc.add_characteristic(self.flow_char)
        ser_svc.add_characteristic(self.rpc_char)
        self.app.add_service(ser_svc)

        self.adv = FlipperAdvertisement(self.bus, local_name)
        self.agent = FlipperPairingAgent(self.bus)
        self.mainloop = GLib.MainLoop()

    def start(self):
        agent_mgr = dbus.Interface(
            self.bus.get_object(BLUEZ_SERVICE_NAME, "/org/bluez"), AGENT_MANAGER_IFACE
        )
        try:
            agent_mgr.RegisterAgent(self.agent.PATH, "DisplayYesNo")
            agent_mgr.RequestDefaultAgent(self.agent.PATH)
            print("[BLE] Pairing agent registered (DisplayYesNo)")
        except Exception as e:
            print(f"[BLE] Agent registration warning: {e}")

        gatt_mgr = dbus.Interface(
            self.bus.get_object(BLUEZ_SERVICE_NAME, self.adapter), GATT_MANAGER_IFACE
        )
        adv_mgr = dbus.Interface(
            self.bus.get_object(BLUEZ_SERVICE_NAME, self.adapter), LE_ADV_MANAGER_IFACE
        )
        gatt_mgr.RegisterApplication(
            self.app.get_path(), {},
            reply_handler=lambda: print("[BLE] GATT application registered"),
            error_handler=lambda e: print(f"[BLE] GATT registration failed: {e}"),
        )
        adv_mgr.RegisterAdvertisement(
            self.adv.get_path(), {},
            reply_handler=lambda: print("[BLE] Advertising as Flipper Pi0 (0x3082)"),
            error_handler=lambda e: print(f"[BLE] Adv registration failed: {e}"),
        )
        print("[BLE] Running GLib mainloop...")
        self.mainloop.run()
