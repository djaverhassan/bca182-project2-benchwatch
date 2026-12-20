"""Record actual MQTT traffic for >=30 minutes; report gaps and resets.

Run with the operator credentials (read access to device topics). A run without
real telemetry fails; this script has no simulation or fixture publishing mode.
"""
import argparse
import json
import os
import threading
import time
import uuid
from pathlib import Path
import paho.mqtt.client as mqtt

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--seconds", type=int, default=1800)
    p.add_argument("--out", default="evidence/soak.json")
    args=p.parse_args()
    if args.seconds<1800:
        p.error("minimum required duration is 1800 seconds")
    records=[]; lock=threading.Lock(); root=os.environ["TOPIC_ROOT"]
    client=mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,client_id="soak-"+uuid.uuid4().hex[:12])
    client.username_pw_set(os.environ["MQTT_USER"] ,os.environ["MQTT_PASSWORD"])
    def connect(c,u,f,r,prop):
        if not r.is_failure: c.subscribe(root+"/#",qos=1)
    def message(c,u,m):
        try: data=json.loads(m.payload)
        except (ValueError,UnicodeError): return
        with lock: records.append({"received_unix_ns":time.time_ns(),"topic":m.topic,"data":data})
    client.on_connect=connect; client.on_message=message
    client.connect(os.getenv("MQTT_HOST","localhost"),int(os.getenv("MQTT_PORT","1883")),30)
    client.loop_start(); started=time.monotonic()
    try:
        while time.monotonic()-started<args.seconds:
            time.sleep(min(30,args.seconds-(time.monotonic()-started)))
            with lock: count=len(records)
            print(f"elapsed={time.monotonic()-started:.0f}s MQTT records={count}",flush=True)
    finally:
        client.disconnect();client.loop_stop()
        duration=time.monotonic()-started
        telemetry=[r for r in records if r["topic"]==root+"/telemetry" and r["data"].get("device_id")==os.environ["DEVICE_ID"]]
        unique={(r["data"].get("boot_id"),r["data"].get("sequence")) for r in telemetry}
        boots={key[0] for key in unique}
        # Fixed-window expectation accounts for outages; a sequence-span-only count would hide them.
        expected=int(duration//5)
        faults=[r for r in telemetry if r["data"].get("valid")!=15]
        summary={"duration_seconds":duration,"expected_at_5s":expected,"received_unique":len(unique),
                 "missing_vs_expected":max(0,expected-len(unique)),"boundary_uncertainty_messages":1,
                 "duplicates":len(telemetry)-len(unique),"boot_sessions":len(boots),
                 "sensor_fault_samples":len(faults),"completed_30_minutes":duration>=1800,
                 "has_real_device_telemetry":bool(telemetry),"records":records}
        Path(args.out).write_text(json.dumps(summary,indent=2)+"\n")
        print(json.dumps({k:v for k,v in summary.items() if k!="records"},indent=2))
    if not telemetry or duration<1800: raise SystemExit(1)

if __name__=="__main__": main()
