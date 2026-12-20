"""Validate untrusted MQTT data and produce InfluxDB line protocol.

UTC is host receipt time; uptime is never misrepresented as wall clock.
This module has no network dependencies, so validation is independently testable.
"""
import json
import math
import re

ID = re.compile(r"^[A-Za-z0-9_-]{1,32}$")
BOOT = re.compile(r"^[0-9a-f]{16}$")
FIELDS = {
    "temperature_c": (-50, 150, 1), "humidity_pct": (0, 100, 1),
    "light_lux": (0, 23000, 2), "proximity": (0, 1023, 4),
    **{f"accel_{a}_g": (-2.01, 2.01, 8) for a in "xyz"},
    **{f"gyro_{a}_dps": (-251, 251, 8) for a in "xyz"},
}

def unique_object(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError("duplicate JSON field")
        obj[key] = value
    return obj

def decode(payload):
    if len(payload) > 2048:
        raise ValueError("oversize payload")
    obj = json.loads(payload, object_pairs_hook=unique_object,
                     parse_constant=lambda x: (_ for _ in ()).throw(ValueError("non-finite JSON")))
    if not isinstance(obj, dict):
        raise ValueError("expected object")
    return obj

def integer(obj, key, maximum=0xffffffff):
    n = obj[key]
    if type(n) is not int or not 0 <= n <= maximum:
        raise ValueError(f"invalid {key}")
    return n

def boolean(obj, key):
    if type(obj[key]) is not bool:
        raise ValueError(f"invalid {key}")
    return obj[key]

def base(obj, expected_device):
    if obj.get("device_id") != expected_device or not ID.fullmatch(expected_device):
        raise ValueError("unexpected device")
    boot = obj.get("boot_id", "")
    if not BOOT.fullmatch(boot):
        raise ValueError("invalid boot ID")
    return {"device_id": expected_device, "boot_id": boot}

def telemetry(obj, device):
    tags = base(obj, device)
    values = {k: integer(obj, k) for k in (
        "sequence", "uptime_ms", "sample_ms", "motion_events", "sensor_cycles",
        "heap_min_bytes", "control_late_ms", "command_drops", "publish_errors")}
    values["valid"] = integer(obj, "valid", 15)
    if (values["uptime_ms"] - values["sample_ms"]) % 2**32 > 3000 and values["valid"]:
        raise ValueError("valid fields marked with stale acquisition time")
    for key, (low, high, mask) in FIELDS.items():
        value = obj[key]
        if not (values["valid"] & mask):
            if value is not None:
                raise ValueError(f"invalid sensor must be null: {key}")
            continue
        if type(value) not in (int, float) or not math.isfinite(value) or not low <= value <= high:
            raise ValueError(f"invalid {key}")
        values[key] = float(value)
    if values["valid"] & 8:
        values["motion"] = boolean(obj, "motion")
    elif obj.get("motion") is not None:
        raise ValueError("invalid IMU must have null motion")
    values["output_on"] = boolean(obj, "output_on")
    values["local_lock"] = boolean(obj, "local_lock")
    return tags, values

def record(kind, obj, device):
    if kind == "telemetry":
        return telemetry(obj, device)
    if kind == "status":
        if obj.get("device_id") != device:
            raise ValueError("unexpected device")
        online = boolean(obj, "online")
        if not online:
            return {"device_id": device}, {"online": False}
        return base(obj, device), {"online": True, "uptime_ms": integer(obj, "uptime_ms"),
                                  "output_on": boolean(obj, "output_on"), "local_lock": boolean(obj, "local_lock")}
    if kind == "ack":
        tags = base(obj, device)
        if not ID.fullmatch(obj.get("command_id", "")) or not ID.fullmatch(obj.get("reason", "")):
            raise ValueError("invalid acknowledgment")
        return tags, {"command_id": obj["command_id"], "reason": obj["reason"],
                      "accepted": boolean(obj, "accepted"), "output_on": boolean(obj, "output_on"),
                      "uptime_ms": integer(obj, "uptime_ms")}
    if kind == "cmd/indicator":
        if set(obj) != {"command_id", "boot_id", "state", "expires_ms"}:
            raise ValueError("invalid command fields")
        if not ID.fullmatch(obj["command_id"]) or not BOOT.fullmatch(obj["boot_id"]) or obj["state"] not in ("ON", "OFF"):
            raise ValueError("invalid command")
        return {"device_id": device, "boot_id": obj["boot_id"]}, {
            "command_id": obj["command_id"], "requested_on": obj["state"] == "ON",
            "expires_ms": integer(obj, "expires_ms")}
    raise ValueError("unexpected topic")

def line_protocol(measurement, tags, fields, timestamp_ns):
    def escape(s):
        return str(s).replace("\\", "\\\\").replace(" ", "\\ ").replace(",", "\\,").replace("=", "\\=")
    def value(v):
        if type(v) is bool:
            return "true" if v else "false"
        if type(v) is int:
            return f"{v}i"
        if type(v) is float:
            return repr(v)
        return '"' + str(v).replace("\\", "\\\\").replace('"', '\\"') + '"'
    return (measurement + "," + ",".join(f"{escape(k)}={escape(v)}" for k, v in sorted(tags.items()))
            + " " + ",".join(f"{escape(k)}={value(v)}" for k, v in sorted(fields.items()))
            + f" {timestamp_ns}")
