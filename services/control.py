"""Authorized command publisher; observes status before constructing expiry."""
import argparse
import json
import os
import statistics
import threading
import time
import uuid
from pathlib import Path
import paho.mqtt.client as mqtt
from schema import decode

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("state", choices=["ON", "OFF", "trials"])
    parser.add_argument("--count", type=int, default=10)
    parser.add_argument("--out", default="command-trials.json")
    args = parser.parse_args()
    if args.state == "trials" and args.count < 10:
        parser.error("the assignment requires at least ten trials")
    root = os.environ["TOPIC_ROOT"]
    latest = {}
    acks = {}
    ready = threading.Event()
    condition = threading.Condition()
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="operator-"+uuid.uuid4().hex[:12])
    client.username_pw_set(os.environ["MQTT_USER"], os.environ["MQTT_PASSWORD"])

    def connect(c, userdata, flags, reason, properties):
        if not reason.is_failure:
            c.subscribe([(root+"/status", 1), (root+"/ack", 1)])

    def message(c, userdata, msg):
        try:
            obj = decode(msg.payload)
            if obj.get("device_id") != os.environ["DEVICE_ID"]:
                return
            with condition:
                if msg.topic.endswith("/status") and obj.get("online"):
                    latest.update(obj, received=time.monotonic())
                    ready.set()
                elif msg.topic.endswith("/ack"):
                    acks[obj["command_id"]] = (time.monotonic(), obj)
                condition.notify_all()
        except (ValueError, KeyError, TypeError):
            return

    client.on_connect, client.on_message = connect, message
    client.connect(os.getenv("MQTT_HOST", "localhost"), int(os.getenv("MQTT_PORT", "1883")), 30)
    client.loop_start()
    results = []
    try:
        if not ready.wait(20):
            raise RuntimeError("No live device status. Check Wi-Fi/broker; no command sent.")
        for index in range(args.count if args.state == "trials" else 1):
            state = ("ON" if index % 2 == 0 else "OFF") if args.state == "trials" else args.state
            with condition:
                age = time.monotonic() - latest["received"]
                if age > 10:
                    raise RuntimeError("device status stale; no command sent")
                command = {"command_id": uuid.uuid4().hex, "boot_id": latest["boot_id"],
                           "expires_ms": (latest["uptime_ms"] + int(age*1000) + 5000) % 2**32, "state": state}
                started = time.monotonic()
                info = client.publish(root+"/cmd/indicator", json.dumps(command, separators=(",", ":")), qos=1, retain=False)
                if info.rc != mqtt.MQTT_ERR_SUCCESS:
                    raise RuntimeError("publish failed")
                condition.wait_for(lambda: command["command_id"] in acks, timeout=8)
                found = acks.pop(command["command_id"], None)
            result = {"command": command, "ack": found[1] if found else None,
                      "round_trip_ms": round((found[0]-started)*1000, 3) if found else None,
                      "passed": bool(found and found[1].get("accepted") and found[1].get("output_on") == (state=="ON"))}
            results.append(result)
            print(json.dumps(result))
            if args.state == "trials":
                time.sleep(1)
    finally:
        client.disconnect()
        client.loop_stop()
        if results:
            latencies = [r["round_trip_ms"] for r in results if r["passed"]]
            summary = {"trials": results, "successful": len(latencies), "attempted": len(results),
                       "latency_basis": "host publish to device ACK receipt; visual change requires observation",
                       "minimum_ms": min(latencies) if latencies else None,
                       "median_ms": statistics.median(latencies) if latencies else None,
                       "maximum_ms": max(latencies) if latencies else None}
            Path(args.out).write_text(json.dumps(summary, indent=2)+"\n")
    if not all(r["passed"] for r in results):
        raise SystemExit(1)

if __name__ == "__main__":
    main()
