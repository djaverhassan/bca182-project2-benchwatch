"""Generate ignored local secrets, broker ACL and firmware configuration.

Run from any folder. Never overwrites an existing environment or Wi-Fi file.
"""
import argparse
import getpass
import json
from pathlib import Path
import secrets
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--prepare-only", action="store_true", help="create local environment without requiring Docker")
    parser.add_argument("--wifi", action="store_true", help="prompt for local Wi-Fi and broker IPv4 address")
    args = parser.parse_args()
    stack = ROOT/"stack"
    envfile = stack/".env"
    if not envfile.exists():
        values = {k: secrets.token_hex(16) for k in ("SPARK_PASSWORD", "INGEST_PASSWORD", "OPERATOR_PASSWORD", "INFLUX_PASSWORD", "GRAFANA_PASSWORD")}
        values.update(INFLUX_TOKEN=secrets.token_hex(32), DEVICE_ID="spark01", TOPIC_ROOT="bca182/djaverhassan/spark01")
        envfile.write_text("".join(f"{k}={v}\n" for k,v in values.items()))
    values = dict(line.split("=",1) for line in envfile.read_text().splitlines() if line and not line.startswith("#"))
    sec = stack/"secrets"
    sec.mkdir(exist_ok=True)
    topic = values["TOPIC_ROOT"]
    acl = (f"user spark\ntopic read {topic}/cmd/indicator\n" +
           "".join(f"topic write {topic}/{kind}\n" for kind in ("telemetry","status","ack")) +
           f"\nuser ingest\ntopic read {topic}/#\n\nuser operator\ntopic read {topic}/#\ntopic write {topic}/cmd/indicator\n")
    (sec/"acl").write_text(acl)
    if not args.prepare_only:
        # The trusted standard broker utility performs password-file conversion.
        # Credentials are sent over stdin, not command-line arguments or logs.
        plaintext = "".join(f"{user}:{values[key]}\n" for user,key in (
            ("spark","SPARK_PASSWORD"),("ingest","INGEST_PASSWORD"),("operator","OPERATOR_PASSWORD")))
        subprocess.run(["docker","run","--rm","-i","--user","0","-v",f"{sec}:/secrets",
                        "--entrypoint","sh","eclipse-mosquitto:2.0.22","-c",
                        "cat > /secrets/passwd && mosquitto_passwd -U /secrets/passwd && chmod 644 /secrets/passwd"],
                       input=plaintext,text=True,check=True)
    if args.wifi:
        target = ROOT/"firmware/include/secrets.h"
        if target.exists():
            raise SystemExit("secrets.h already exists; edit it locally to change settings")
        import ipaddress
        host = str(ipaddress.IPv4Address(input("Broker PC's LAN IPv4 address: ").strip()))
        ssid = input("2.4 GHz WPA2 SSID: ")
        password = getpass.getpass("Wi-Fi password (8–31 characters for this RW007 protocol): ")
        if not 1<=len(ssid.encode())<=32 or not 8<=len(password.encode())<=31:
            raise SystemExit("Wi-Fi settings exceed supported RW007 limits")
        cfg = dict(WIFI_SSID=ssid,WIFI_PASSWORD=password,MQTT_HOST=host,MQTT_USER="spark",
                   MQTT_PASSWORD=values["SPARK_PASSWORD"],DEVICE_ID=values["DEVICE_ID"],TOPIC_ROOT=topic)
        port = int(values.get("MQTT_HOST_PORT", "1883"))
        target.write_text(f"#pragma once\n#define MQTT_PORT_NUMBER {port}\n" +
                          "".join(f"#define {k} {json.dumps(v,ensure_ascii=True)}\n" for k,v in cfg.items()))
    print("Local configuration ready. Credentials are in ignored stack/.env; no secrets printed.")
    if args.prepare_only:
        print("Run setup.py again without --prepare-only after Docker is running to create the broker password file.")

if __name__ == "__main__":
    main()
