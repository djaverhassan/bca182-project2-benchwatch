"""Rebuild the provisioned Grafana dashboard (no generated sensor data)."""
import json
from pathlib import Path

panels = []
def query(measurement, fields, tail=""):
    select = " or ".join(f'r._field == "{f}"' for f in fields)
    return (f'from(bucket: "benchwatch")\n  |> range(start: v.timeRangeStart, stop: v.timeRangeStop)\n'
            f'  |> filter(fn: (r) => r._measurement == "{measurement}" and r.device_id == "spark01")\n'
            f'  |> filter(fn: (r) => {select})\n'+tail)

def panel(title, fields, unit, x, y, w=12, kind="timeseries", measurement="bench_telemetry", tail="", thresholds=None, agg="mean"):
    if kind == "timeseries":
        # Downsample to the panel's pixel resolution: a 30-day raw query returns ~518k rows per field.
        # At short ranges v.windowPeriod is below the 5 s publish period, so raw points pass through.
        tail = (tail + "\n" if tail else "") + f"  |> aggregateWindow(every: v.windowPeriod, fn: {agg}, createEmpty: false)"
    defaults = {"unit": unit, "color": {"mode": "palette-classic"},
                "custom": {"spanNulls": False}}
    if thresholds:
        defaults["thresholds"] = {"mode": "absolute", "steps": thresholds}
        defaults["color"] = {"mode": "thresholds"}
    panels.append({"id": len(panels)+1, "title": title, "type": kind,
        "datasource": {"type": "influxdb", "uid": "benchwatch-influx"},
        "gridPos": {"x": x, "y": y, "w": w, "h": 8},
        "fieldConfig": {"defaults": defaults, "overrides": []},
        "options": {"reduceOptions": {"calcs": ["lastNotNull"], "fields": "", "values": False},
                    "colorMode": "background", "legend": {"displayMode": "list", "placement": "bottom"}},
        "targets": [{"refId": "A", "query": query(measurement, fields, tail)}]})

panel("Temperature — demonstration band 15–35 °C", ["temperature_c"], "celsius", 0, 0,
      thresholds=[{"color":"blue","value":None},{"color":"green","value":15},{"color":"red","value":35}])
panel("Relative humidity — demonstration limit 80%", ["humidity_pct"], "percent", 12, 0,
      thresholds=[{"color":"green","value":None},{"color":"red","value":80}])
panel("Ambient light", ["light_lux"], "lux", 0, 8)
panel("Proximity — raw counts, not distance", ["proximity"], "short", 12, 8)
panel("Acceleration XYZ — uncalibrated", [f"accel_{a}_g" for a in "xyz"], "g", 0, 16)
panel("Angular velocity XYZ", [f"gyro_{a}_dps" for a in "xyz"], "degree/s", 12, 16)
panel("Motion / tilt event", ["motion"], "bool", 0, 24, 8,
      tail='  |> map(fn: (r) => ({r with _value: if r._value then 1 else 0}))',
      thresholds=[{"color":"green","value":None},{"color":"red","value":1}], agg="max")
panel("Motion event count since boot", ["motion_events"], "short", 8, 24, 8, "stat", tail="  |> last()")
panel("Sensor validity — 15 means all readings valid", ["valid"], "short", 16, 24, 8, "stat", tail="  |> last()")
panel("Device online — status must be younger than 20 s", ["online"], "bool", 0, 32, 8, "stat", "bench_status",
      '  |> group(columns: ["device_id"])\n  |> last()\n  |> map(fn: (r) => ({r with _value: if r._value and (int(v: now()) - int(v: r._time)) < 20000000000 then 1 else 0}))',
      [{"color":"red","value":None},{"color":"green","value":1}])
panel("Seconds since telemetry — stale above 15 s", ["sequence"], "s", 8, 32, 8, "stat",
      tail='  |> group(columns: ["device_id"])\n  |> last()\n  |> map(fn: (r) => ({r with _value: float(v: int(v: now()) - int(v: r._time)) / 1000000000.0}))',
      thresholds=[{"color":"green","value":None},{"color":"red","value":15}])
panel("Last telemetry receipt (host UTC)", ["received_unix_ms"], "dateTimeAsIso", 16, 32, 8, "stat", tail="  |> group(columns: [\"device_id\"])\n  |> last()")
panel("Requested red LED state", ["requested_on"], "bool", 0, 40, 8, "stat", "bench_cmd_indicator", "  |> group(columns: [\"device_id\"])\n  |> last()")
panel("Actual red LED state (GPIO readback)", ["output_on"], "bool", 8, 40, 8, "stat", tail="  |> group(columns: [\"device_id\"])\n  |> last()")
panel("Local control override active", ["local_lock"], "bool", 16, 40, 8, "stat", tail="  |> group(columns: [\"device_id\"])\n  |> last()")
panel("Minimum free RTOS heap", ["heap_min_bytes"], "bytes", 0, 48, agg="min")
panel("Fault counters", ["command_drops","publish_errors","control_late_ms"], "short", 12, 48, agg="max")

doc = {"uid":"benchwatch", "title":"BenchWatch | Spark-1", "schemaVersion":39, "version":1,
       "refresh":"5s", "timezone":"browser", "time":{"from":"now-30m","to":"now"},
       "tags":["BCA182","STM32F407"], "panels":panels, "editable":True}
path = Path(__file__).resolve().parents[1]/"stack/grafana/dashboards/benchwatch.json"
path.parent.mkdir(parents=True, exist_ok=True)
path.write_text(json.dumps(doc,indent=2)+"\n")
print(path)
