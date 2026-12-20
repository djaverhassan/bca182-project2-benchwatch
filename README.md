# BenchWatch — BCA182 Project 2

An RT-Spark **HW1.1 / STM32F407ZGT6** laboratory equipment-condition monitor.
The board samples its fitted climate, light/proximity and six-axis motion sensors,
drives local feedback, and implements MQTT telemetry and ON/OFF indicator control.
An ingestion service stores measurements in InfluxDB; Grafana supplies history and
current-state views.

**Status:** firmware has been built with PlatformIO and uploaded to the actual
board. FreeRTOS and real sensor acquisition have been observed over COM4. RW007
firmware identification works. Docker services, Wi-Fi association, end-to-end
MQTT control and the required reliability trials are **not yet demonstrated**.
See [verification](docs/verification.md) for measured evidence and open issues.
This is not yet a completed course submission.

## Project at a glance

| Area | Project choice |
| --- | --- |
| Purpose | Desk-side laboratory equipment-condition monitor |
| Device | RT-Spark HW1.1, STM32F407ZGT6 at 168 MHz |
| Runtime | STM32 HAL + FreeRTOS 11.1.0; PlatformIO / STM32Cube |
| Inputs | AHT21 temperature/humidity, AP3216C light/proximity, ICM20608 six-axis IMU, local buttons |
| Local feedback | LCD, RGB matrix, red/blue indicators and motion buzzer |
| Transport / storage | RW007 Wi-Fi, MQTT, Mosquitto, validating ingestion, InfluxDB |
| Visualization / control | Grafana dashboard and authenticated operator command tool |
| Verification state | Firmware build/upload and selected software checks observed; integration and reliability tests remain pending |

### System architecture

The device keeps acquisition and local control on the microcontroller. The host
stack handles message validation, durable buffering during database interruptions,
longer-term storage, dashboards and operator commands.

```mermaid
flowchart LR
	subgraph Device[RT-Spark HW1.1]
		Sensors[AHT21 / AP3216C / ICM20608] --> Sample[FreeRTOS sensor task]
		Sample --> Snapshot[Latest sample queue]
		Snapshot --> Display[LCD and RGB matrix]
		Snapshot --> Radio[RW007 and lwIP MQTT]
		Buttons[Local buttons] --> Control[FreeRTOS control task]
		Commands[Incoming command] --> Control
		Control --> Outputs[Red indicator and buzzer]
		Control --> Radio
	end
	Radio -->|telemetry, status, ACK| Broker[Mosquitto]
	Broker --> Ingest[Ingestion validation and SQLite outbox]
	Ingest --> DB[InfluxDB]
	DB --> Dashboard[Grafana]
	Operator[Operator tool] -->|authorized ON/OFF| Broker
	Broker -->|command| Radio
```

The diagram describes the implemented design, not an end-to-end test result.
Wi-Fi association, broker operation, database persistence and remote actuation
still need the live verification documented in [the test matrix](docs/verification.md).

### Measurement and message path

| Stage | Responsibility | Current evidence boundary |
| --- | --- | --- |
| Sample | Read climate/light every 2 s and IMU every 250 ms | Sensor acquisition observed on the physical board; light response and IMU calibration need follow-up |
| Decide / display | Update motion state, local outputs and display | Firmware runs; physical visual, button and buzzer confirmation remains pending |
| Publish | Send MQTT telemetry/status every 5 s; receive commands and report actual GPIO state | Radio firmware probe observed; Wi-Fi/MQTT flow not yet demonstrated |
| Validate / buffer | Check schema and device identity; persist accepted messages in SQLite WAL outbox | Unit-tested; live broker/database recovery remains pending |
| Store / inspect | Write InfluxDB measurements and render provisioned Grafana panels | Configuration exists; containers and end-to-end data have not been validated |

```mermaid
sequenceDiagram
	participant S as Sensors / FreeRTOS
	participant B as Board MQTT client
	participant M as Mosquitto
	participant I as Ingestion service
	participant D as InfluxDB
	participant G as Grafana
	S->>B: Latest measurements and health
	B->>M: Telemetry (QoS 1)
	M->>I: Device message
	I->>I: Validate and write to SQLite outbox
	I->>D: Persist accepted measurement
	G->>D: Query dashboard time range
```

The PDF requires meaningful commits, not a branch per step. This repository uses
`main` with milestone commits. [Assignment analysis](docs/requirements.md)

## 1. Check the hardware

Use USB-DBG with a data cable and switch on the board. The owner confirmed HW1.1.
The fitted AHT21 is handled explicitly; the PDF's AHT10 name is a revision
difference. Do not attach 5 V signals to the 3.3 V sensor buses.

Read [the pin map and complete inventory](docs/hardware.md). The starting firmware
was backed up and verified locally before uploading:
`.tools/backups/before-project2-flash.bin` (1 MiB, ignored by Git). Its SHA-256 is
`684c4b959bddfe5d72b9a920b8bffe326c5a5426c3c23b42fa87d4370019cd74`.
Keep a separate copy of that backup. It is not included in a fresh clone.

## 2. Build and check the board

Install VS Code with PlatformIO. Open **firmware** as the PlatformIO project.
In a PlatformIO terminal, from the repository root:

```powershell
pio run -d firmware -e bringup
pio run -d firmware -e bringup -t upload
pio device monitor -p COM4 -b 115200
```

Expected: LCD board-check message and 500 ms serial heartbeats. Exit the monitor
before uploading. Upload replaces the application in internal flash.

```powershell
pio run -d firmware -e spark
pio run -d firmware -e spark -t upload
pio device monitor -p COM4 -b 115200 --filter log2file
```

Use `pio device list` to find the port on another PC. `spark` targets the confirmed
AHT21 board. `spark_aht10` is a build-only alternative for a physically verified
AHT10 variant; do not use it on this HW1.1 board. No Arduino or RT-Thread runtime
is used. PlatformIO downloads STM32Cube and the Arm toolchain; FreeRTOS 11.1.0 is
vendored with its license.

LEFT turns the red indicator off; RIGHT toggles it. Either establishes a
10-second local override that rejects remote commands. At startup the red LED is
off and the buzzer is silent. Movement produces a brief tone; the matrix shows
green for valid stationary readings and red for motion or missing readings.
Blue pulses as a control-task heartbeat. UP/DOWN and IR activity are diagnosed
over serial. The LCD shows measurements, output and network state.

## 3. Prepare the host services

Install a supported Docker Engine with Compose v2 (Docker Desktop with Linux
containers on Windows), and Python 3.11 or newer. Docker is not installed on the
development PC at the recorded verification date. The following setup is prepared
for you to run; its containers have not been validated here.

```powershell
python -m venv .venv
.venv\Scripts\python.exe -m pip install -r services/requirements.txt
.venv\Scripts\python.exe tools/setup.py --wifi
docker compose --project-directory stack -f stack/compose.yaml up -d --build
docker compose --project-directory stack -f stack/compose.yaml logs -f ingestion
```

The setup script asks locally for the **broker PC's LAN IPv4 address**, a **2.4 GHz
WPA2** SSID and password. The RW007 join layout supports 8–31 password bytes. Use a
compatible network. Keep the host address stable (DHCP reservation). `localhost`
is not the PC's address from the board. Allow inbound TCP 1883 from the board on
your private network; do not expose this lab broker to the internet. The device
transport is authenticated MQTT over TCP, **without TLS**, intended for a trusted
isolated WPA2 lab LAN and a harmless indicator output.

If another broker already uses host port 1883, add `MQTT_HOST_PORT=1884` (or another
free port) to `stack/.env` **before** running `setup.py --wifi`. Compose publishes
the broker on that port, `tools/run_host.py` connects to it, and setup writes it to
`secrets.h` as `MQTT_PORT_NUMBER`. Open that port, not 1883, in the firewall.

Setup generates ignored `stack/.env`, `stack/secrets/passwd`, `stack/secrets/acl`
and `firmware/include/secrets.h`. It uses separate broker users: device, ingestion
and operator. Anonymous access is disabled and ACLs restrict topic access. Retained
messages are disabled. Never commit these local files. Existing `.env` and
`secrets.h` are preserved; edit them locally when changing your settings.

`tools/setup.py --prepare-only` can generate the environment without Docker;
run it again without that flag after Docker starts to create the broker password
file. The current workspace has only been prepared this way.

Build and upload `spark` again after configuring Wi-Fi. Look for RW007 version,
DHCP address and `MQTT connection=0`. A network failure must not stop measurements.
`wifi=Local` means credentials are empty. `Setup` means unsupported credentials.
`Radio?` means the radio probe exhausted its timeout; `Retry` means link recovery.

Open [Grafana](http://localhost:3000), sign in as `admin` with `GRAFANA_PASSWORD`
from your local `.env`, and open **BCA182 → BenchWatch | Spark-1**. InfluxDB is at
[localhost:8086](http://localhost:8086), user `admin`, password `INFLUX_PASSWORD`.
The database bucket is `benchwatch`, organization `bca182`, retention 30 days.
These HTTP interfaces bind to localhost. The Influx token in this lab setup is
the bootstrap admin token; keep `.env` private.

## 4. Demonstrate control and record real evidence

```powershell
.venv\Scripts\python.exe tools/run_host.py control ON --out evidence/on.json
.venv\Scripts\python.exe tools/run_host.py control OFF --out evidence/off.json
.venv\Scripts\python.exe tools/run_host.py control trials --count 10 --out evidence/command-trials.json
.venv\Scripts\python.exe tools/run_host.py soak --seconds 1800 --out evidence/soak.json
```

Alternatively use the Compose control service:

```powershell
docker compose --project-directory stack -f stack/compose.yaml run --rm control trials --out /evidence/command-trials.json
```

The publisher waits for live status, includes the current boot ID and a short
uptime-based expiry, and correlates ACKs by command ID. ACK state is GPIO readback;
you still need to observe and photograph the LED. No tool fabricates readings or
marks absent evidence as passed. Run the [test matrix](docs/verification.md),
including invalid commands, local override, controlled changes and broker loss.

To test broker recovery, stop and start **only** Mosquitto with Compose while
recording serial output. Use `stop influxdb` / `start influxdb` separately to
check outbox recovery. `docker compose ... down` preserves named volumes; adding
`-v` would erase database/outbox volumes and is not part of the test procedure.

## 5. Software checks and report

```powershell
.venv\Scripts\python.exe -m pip install -r tests/requirements.txt
.venv\Scripts\python.exe -m unittest discover -s tests -v
.venv\Scripts\python.exe tools/test_model.py
pio run -d firmware -e bringup -e spark -e spark_aht10
```

The C test runner uses the installed PlatformIO Arm compiler and Unicorn to
execute the actual model code. These are software checks, not substitutes for
board or Docker integration tests. [Report](docs/report.md) ·
[protocol/schema](docs/protocol.md) · [source attribution](docs/sources.md) ·
[evidence](evidence/README.md).

Finish the report's physical observations, photographs, Grafana/database
screenshots, 30-minute results and ten-trial measurements before submission.
