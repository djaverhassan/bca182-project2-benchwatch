# MQTT, storage and time contract

Default device `spark01`, root `bca182/djaverhassan/spark01`. Update firmware
settings, local `.env`, generated ACL and dashboard device filter together if
renaming. UTF-8 JSON, QoS 1. Telemetry/status every 5 s while connected; broker
retention disabled and device uses clean sessions. No telemetry is generated from
fixtures. Missing sensor fields are JSON `null`, never zeros standing in for data.

| Suffix | Direction | Content |
| --- | --- | --- |
| `/telemetry` | Device → ingestion | Device/boot ID, sequence, uptime/sample ms, validity mask, sensor values, events, actual output, RTOS diagnostics |
| `/status` | Device → subscribers | Online, boot ID, uptime, actual output and local override; last will reports offline |
| `/cmd/indicator` | Operator → device | Exactly command_id, boot_id, expires_ms, state |
| `/ack` | Device → subscribers | command_id, accepted, reason, actual output, boot ID and uptime |

Example command shape (illustrative, not a valid live command):

```json
{"command_id":"example-1","boot_id":"0123456789abcdef","expires_ms":5000,"state":"ON"}
```

Use the publisher tool so boot ID and expiry come from fresh status. ON/OFF are
idempotent. The parser rejects duplicates, unknown fields, extra trailing data,
embedded NUL, string escapes, overlong input, invalid states and integer overflow.
IDs are 1–32 ASCII letters/digits/underscore/hyphen; boot ID is 16 characters and
must equal this boot's hardware-RNG identifier. Expiry must be 1–10000 ms ahead,
using wrap-safe arithmetic. The operator requests a 5-second expiry. Sixteen
recent accepted IDs are remembered. A local override rejects all remote changes
for ten seconds; a later valid command can then change state. No command actuates
when there is no space for its ACK. Malformed messages produce an `invalid` ACK
where queue capacity allows; oversize messages are safely dropped and counted.

ACLs enforce publisher identity at the broker. Boot ID is freshness context, not
authentication. TCP MQTT is unencrypted; this is a trusted isolated lab LAN with
WPA2 and a harmless LED, not an internet deployment. No TLS support is claimed.
Status refresh is 5 s, last-will keepalive 15 s; Grafana additionally marks stale
status after 20 s and telemetry after 15 s.

## InfluxDB

Bucket `benchwatch`, organization `bca182`, retention 30 days. Measurements:
`bench_telemetry`, `bench_status`, `bench_cmd_indicator`, `bench_ack`. Tags:
`device_id`, `boot_id` where available. Command IDs remain fields to avoid creating
a new time series per command. `received_unix_ms` is provided for dashboard display.

| Signal | Device interval | Field / unit |
| --- | --- | --- |
| AHT temperature / humidity | 2 s | temperature_c / °C, humidity_pct / %RH |
| Light / proximity | 2 s | light_lux / nominal lx, proximity / 10-bit count |
| Accelerometer XYZ | 250 ms | accel_x_g, accel_y_g, accel_z_g / g |
| Gyroscope XYZ | 250 ms | gyro_x_dps, gyro_y_dps, gyro_z_dps / °/s |
| Movement decision / cumulative rising events | 250 ms | motion / bool, motion_events / count |
| Latest combined snapshot | Publish every 5 s | sample_ms is latest acquisition cycle; climate/light may be up to 2 s older |
| Device / transport health | Publish every 5 s | sequence, uptime_ms, sensor_cycles, heap_min_bytes, control_late_ms, command_drops, publish_errors |

No high-frequency IMU waveform is retained: telemetry contains the latest axes
and cumulative motion-event count, so a brief event between publications is still
counted. Motion threshold: |X| or |Y| >0.5 g, or any gyro axis >30 °/s. It is a
classroom movement cue, not calibrated metrology. Climate demonstration thresholds
are 15–35 °C and 25–80% RH; Grafana currently highlights upper RH and temperature
thresholds. Proximity is not a distance estimate.

The ingestion host must have its system clock synchronized. Influx timestamps are
**host UTC receipt time**, not acquisition UTC. Device uptime and sample time retain
ordering and freshness context. Boot ID separates resets; uptime wraps after about
49.7 days. RTC diagnostics are explicitly unsynchronized and are not used as UTC.

The ingestion service validates types, ranges, device identity and mask/null
consistency. It stores validated line protocol in a SQLite WAL outbox before
acknowledging MQTT. It deduplicates telemetry by device+boot+sequence for seven
days. Database retries reuse the original receipt timestamp. Storage errors exit
without acknowledgment so the persistent ingestion session can receive QoS1
redelivery after restart. Invalid payloads are logged/rejected/acknowledged to
avoid poison-message loops. Outbox capacity is 200000 records. Broker and disk
capacity are finite; exhaustion is reported, not presented as lossless operation.

The device has no durable telemetry spool: sensing continues during a network
outage but unpublished snapshots are lost. The 30-minute collector compares fixed
5-second expected counts with received unique counts so outages aren't hidden by
looking only at a sequence range. QoS1 acceptance into lwIP is not proof of database
persistence; inspect actual records and Grafana alongside collector output.
