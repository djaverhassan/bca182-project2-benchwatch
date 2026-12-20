"""Run operator tools with ignored local .env credentials; no secret printing."""
import os
from pathlib import Path
import subprocess
import sys
root=Path(__file__).resolve().parents[1]
if len(sys.argv)<2 or sys.argv[1] not in ("control","soak"):
    raise SystemExit("Usage: python tools/run_host.py control ON|OFF|trials [options] OR soak [options]")
config=dict(line.split("=",1) for line in (root/"stack/.env").read_text().splitlines() if line and not line.startswith("#"))
env=os.environ.copy()
env.update(MQTT_HOST="127.0.0.1",MQTT_PORT=config.get("MQTT_HOST_PORT","1883"),MQTT_USER="operator",
           MQTT_PASSWORD=config["OPERATOR_PASSWORD"],DEVICE_ID=config["DEVICE_ID"],TOPIC_ROOT=config["TOPIC_ROOT"])
script=root/("services/control.py" if sys.argv[1]=="control" else "tools/soak.py")
raise SystemExit(subprocess.call([sys.executable,str(script),*sys.argv[2:]],env=env,cwd=root))
