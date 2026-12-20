"""MQTT -> durable SQLite outbox -> InfluxDB. No synthetic measurements."""
import logging
import os
import signal
import sqlite3
import threading
import time
from pathlib import Path
import paho.mqtt.client as mqtt
from influxdb_client import InfluxDBClient
from influxdb_client.client.write_api import SYNCHRONOUS
from schema import decode, record, line_protocol

LOG = logging.getLogger("ingest")

class Outbox:
    def __init__(self, path):
        self.lock = threading.Lock()
        self.db = sqlite3.connect(path, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("CREATE TABLE IF NOT EXISTS outbox (id INTEGER PRIMARY KEY, line TEXT NOT NULL)")
        self.db.execute("CREATE TABLE IF NOT EXISTS seen (key TEXT PRIMARY KEY, at INTEGER NOT NULL)")
        self.db.commit()

    def put(self, line, key=None):
        with self.lock, self.db:
            if key and self.db.execute("SELECT 1 FROM seen WHERE key=?", (key,)).fetchone():
                return False
            # Capacity covers >5 days at 5-second telemetry plus status/commands.
            if self.db.execute("SELECT count(*) FROM outbox").fetchone()[0] >= 200000:
                raise RuntimeError("outbox capacity reached")
            self.db.execute("INSERT INTO outbox(line) VALUES (?)", (line,))
            if key:
                self.db.execute("INSERT INTO seen VALUES (?,?)", (key, int(time.time())))
                self.db.execute("DELETE FROM seen WHERE at < ?", (int(time.time()) - 7*86400,))
            return True

    def batch(self):
        with self.lock:
            return self.db.execute("SELECT id,line FROM outbox ORDER BY id LIMIT 100").fetchall()

    def done(self, rows):
        with self.lock, self.db:
            self.db.executemany("DELETE FROM outbox WHERE id=?", [(r[0],) for r in rows])

def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    root = os.environ["TOPIC_ROOT"]
    device = os.environ["DEVICE_ID"]
    path = Path(os.getenv("OUTBOX_PATH", "/data/outbox.sqlite3"))
    path.parent.mkdir(parents=True, exist_ok=True)
    box = Outbox(path)
    stop = threading.Event()
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="benchwatch-ingest", clean_session=False)
    client.username_pw_set(os.environ["MQTT_USER"], os.environ["MQTT_PASSWORD"])
    client.manual_ack_set(True)
    client.reconnect_delay_set(1, 30)

    def connected(c, userdata, flags, reason, properties):
        if reason.is_failure:
            LOG.error("broker rejected connection: %s", reason)
            return
        c.subscribe([(root + "/" + x, 1) for x in ("telemetry", "status", "ack", "cmd/indicator")])
        LOG.info("broker connected")

    def receive(c, userdata, msg):
        try:
            kind = msg.topic[len(root)+1:]
            obj = decode(msg.payload)
            tags, fields = record(kind, obj, device)
            ns = time.time_ns()
            # Field permits a readable Last received time panel without treating uptime as UTC.
            fields["received_unix_ms"] = ns // 1_000_000
            key = f"{device}:{obj['boot_id']}:{obj['sequence']}" if kind == "telemetry" else None
            line = line_protocol("bench_" + kind.replace("/", "_"), tags, fields, ns)
            box.put(line, key)
        except (ValueError, KeyError, TypeError, UnicodeError) as exc:
            LOG.warning("rejected %s: %s", msg.topic, exc)
        except (sqlite3.Error, RuntimeError):
            LOG.exception("durable storage failed; exiting without acknowledgment for broker redelivery")
            os._exit(1)  # Compose restarts; persistent broker session redelivers QoS1.
        c.ack(msg.mid, msg.qos)

    client.on_connect = connected
    client.on_message = receive
    client.connect_async(os.getenv("MQTT_HOST", "mosquitto"), int(os.getenv("MQTT_PORT", "1883")), 30)
    client.loop_start()
    signal.signal(signal.SIGTERM, lambda *args: stop.set())
    signal.signal(signal.SIGINT, lambda *args: stop.set())
    with InfluxDBClient(url=os.getenv("INFLUX_URL", "http://influxdb:8086"), token=os.environ["INFLUX_TOKEN"], org="bca182", timeout=10000) as db:
        write = db.write_api(write_options=SYNCHRONOUS)
        while not stop.is_set():
            rows = box.batch()
            if not rows:
                stop.wait(1)
                continue
            try:
                write.write(bucket="benchwatch", org="bca182", record=[r[1] for r in rows])
                box.done(rows)
                LOG.info("persisted %d records", len(rows))
            except Exception:
                LOG.exception("Influx unavailable; queued records retained")
                stop.wait(5)
    client.disconnect()
    client.loop_stop()

if __name__ == "__main__":
    main()
