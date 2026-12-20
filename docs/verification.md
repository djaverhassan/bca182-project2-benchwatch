# Verification matrix and current results

**Date:** 2026-12-20. PASS is restricted to the scope stated. OBSERVED is not a
complete functional pass. PENDING means no result has been obtained. Hardware
revision and permission to back up/flash were confirmed by the owner.

| Test | Input / expected result | Observed result / artifact | Result |
| --- | --- | --- | --- |
| Original application backup | Read and verify 1 MiB without altering contents | Local ignored binary, hash in README; `evidence/flash-backup.txt` | PASS |
| Board-check build/upload | PlatformIO HAL/FreeRTOS image, upload verify | `evidence/upload-bringup.txt` | PASS |
| FreeRTOS board execution | 500 ms heartbeat | `evidence/bringup-serial.txt` | PASS |
| Application build/upload | HAL/FreeRTOS + sensors + network modules compile and verify | `evidence/upload-spark.txt` | PASS |
| AHT21 read | Valid CRC; changing climate with units | `valid=0f`, about 30 °C / 79.5% RH in serial. Deliberate environmental stimulus not confirmed. | OBSERVED |
| AP3216C proximity | Near/far object produces repeatable counts | Counts vary in capture; controlled near/far test not confirmed. | OBSERVED |
| AP3216C light | Illuminate/cover yields changing lx | Initial logs stay at 0 lx. Need controlled light test; do not mark pass. | PENDING |
| ICM six axes | Identity and range readback; motion event | ID AF, ranges 00, gyro active. Z ≈1.52 g is anomalous for expected flat/still 1 g; reset/config readback did not remove it. | INVESTIGATE |
| LCD | Correct ID and visible updating values | ID 0x81B3; visible display confirmation still required | OBSERVED |
| Matrix | Low-brightness green/red status | DMA completion=1; visual color/brightness confirmation pending | OBSERVED |
| Keys / LED / buzzer | RIGHT toggle, LEFT off, motion tone | Firmware running; user observation and photo/audio not yet provided | PENDING |
| IR receiver | Handset stimulus increases edge count | Initial counter 0; no handset confirmed | PENDING |
| Flash | Read-only JEDEC probe | EF4017 read successfully, different capacity than schematic | PASS (identification only) |
| microSD | Detect and inspect inserted media | card_present=0, no media test possible | NOT FITTED / media absent |
| RTC | LSE counter progresses, clearly unsynchronized | Inspect latest startup/serial capture for rtc_running and counter progression; battery retention requires separate test | OBSERVED / retention pending |
| RW007 | Probe module and firmware | Version RW007_2.1.0-a7a0d089-57; empty first transaction recovered by retry | PASS (probe only) |
| Concurrent sensing | Radio probe/retry does not stop sampling/control | Samples and control heartbeat continue; serial control lateness initially 0 ms | OBSERVED, not worst-case proof |
| Strict C command parser | Malformed/truncated/duplicate/overflow inputs rejected | `tools/test_model.py`, actual ARM machine-code execution under Unicorn | PASS (software) |
| C sensor conversion | Known fixtures, CRC reject, overflow mask, full IMU axes | `tests/model_test.c` | PASS (software) |
| Ingestion schema | Invalid values/types/device/masks rejected | Nine Python unit tests | PASS (software) |
| Durable outbox | Restart retains records; duplicate telemetry suppressed | SQLite reopen and dequeue/dedup unit test | PASS (software) |
| Compose/dashboard syntax | YAML/JSON parse; required services/panels exist | 5 services, 17 panels; syntax parse only | PASS (syntax only) |
| Wi-Fi association/DHCP | Correct private credentials yield LAN address | No Wi-Fi credentials configured | PENDING |
| Telemetry persistence | Real board → MQTT → InfluxDB → Grafana | Docker not installed/running here; no hosted result | PENDING |
| Two remote commands | ON and OFF, visible LED change, correlated ACK | Run command tool after services are live | PENDING |
| Malformed/unauthorized command | No actuation; reject/drop, unauthorized ACL publish denied | Parser tests cover malformed syntax only; broker/device trial pending | PENDING |
| Expiry/replay/local override | Wrong boot, expired, repeat ID and local override reject | Software expiry tests pass; full device trials pending | PENDING |
| Network recovery | Stop/start broker, then Wi-Fi; no reflash; sensing survives | Perform with real credentials and broker; archive logs | PENDING |
| Database recovery | Stop/start InfluxDB; outbox drains original timestamps | Durable storage unit test only; live outage pending | PENDING |
| 30-minute run | About 360 telemetry messages, missing/reset/fault accounting | Run `tools/run_host.py soak --seconds 1800`; no fabricated run exists | PENDING |
| ≥10 command trials | Report minimum/median/maximum and failures | Run control trials; no latency results yet | PENDING |

`controlled-changes-serial.txt` is a raw capture taken while requesting manual
stimuli. Its filename is not proof that a person performed those stimuli.

## Bench procedure

1. Photograph the PCB revision, fitted parts, cabling and LCD. Save the USB upload
   verification and startup IDs. Check a 3.3 V supply and no pin conflicts.
2. Keep the board flat and still. Record XYZ gravity magnitude; rotate each axis
   through ±g to investigate offset/scale. Do not apply an arbitrary software
   scaling to make an unexplained anomaly disappear. Compare against an external
   reference if accuracy is claimed.
3. Cover/uncover AP3216C and move a light source; move a card near/far. Gently vary
   ambient humidity/temperature without wetting or heating electronics. Capture
   each change with timestamps and units.
4. Check all four keys and both indicators. RIGHT toggles red and LEFT forces off.
   Observe a brief buzzer tone and matrix color on movement. Try an IR handset if
   available; otherwise record the accessory limitation.
5. Start the host stack, upload configured firmware, confirm a LAN address and
   MQTT acceptance, then match one real telemetry record in MQTT, Influx and
   Grafana. Capture all mandatory panels and identify receipt UTC vs sample uptime.
6. Send ON and OFF. Confirm visible output and ACK actual state. Press LEFT then
   attempt remote ON within ten seconds: expect `local_override`, no change.
   Send malformed JSON, wrong boot ID and expired command using an authenticated
   MQTT client; expect reject/drop. Check an unprivileged account cannot publish.
7. Start the 30-minute collector and a serial logger. Stop/restart broker, then
   interrupt Wi-Fi briefly. Note exact times and keep sensing/control under
   observation. In a separate case stop/restart InfluxDB and inspect outbox drain.
8. Run ten alternating control trials with no local override. Report all attempts,
   rejected/timeouts and min/median/max for successful trials, not just the best.
9. Review serial resets, uptime/boot changes, validity, heap/stack and queue loss.
   Compare fixed-window expected telemetry with unique receipts (±1 boundary
   message uncertainty); inspect database and dashboard consistency separately.

Save photos/screenshots and sanitized captures in `evidence/`. Review secrets
before committing; `evidence/raw/` is intentionally ignored. Update this table
with observed behavior and pass/fail only after actually performing each case.
