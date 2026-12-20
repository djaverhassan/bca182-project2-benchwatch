# Laboratory report — BenchWatch

**Course:** BCA182 Embedded Systems Programming, Project 2  
**Author/group/section:** complete before submission  
**Hardware:** RT-Spark HW1.1, STM32F407ZGT6  
**Verification date:** 2026-12-20  
**Submission status:** implementation and partial hardware validation; networked
demonstration and final evidence remain outstanding.

## Problem and application

BenchWatch monitors the conditions around a laboratory instrument on a desk.
Temperature/humidity describe its immediate environment; ambient light and
proximity show changes in exposure or objects placed near the board; acceleration
and angular velocity identify movement. A brief local tone and RGB status draw
attention to movement or missing measurements. An authorized operator can turn a
red inspection indicator on/off, while the person at the desk has temporary
priority through physical buttons. This is a teaching demonstrator, not a
calibrated instrument or protection system for valuable equipment.

Environmental, light/proximity and motion measurements are all required by the
assignment and have distinct roles. The board's AHT21 is used instead of assuming
the PDF's AHT10 label matches this hardware revision. Raw proximity counts are
kept separate from distance. Motion thresholds are intentionally simple enough
to demonstrate by tilting the board. The initial Z-axis anomaly must be resolved
or explicitly reported before making accuracy claims.

## Architecture

```mermaid
flowchart LR
  S[AHT21 + AP3216C + ICM20608] --> A[HAL acquisition task]
  A --> Q[Latest sample queue]
  Q --> N[Network task: RW007 + lwIP MQTT]
  Q --> D[LCD + RGB matrix]
  N --> B[Authenticated Mosquitto]
  B --> I[Validating ingestion + SQLite outbox]
  I --> DB[InfluxDB]
  DB --> G[Grafana dashboard]
  O[Authorized command publisher] --> B
  B --> N
  N --> CQ[Command queue]
  CQ --> C[Control task]
  K[Local buttons] --> C
  C --> LED[Red LED + buzzer]
  C --> AQ[Acknowledgment queue]
  AQ --> N
```

The broker transports messages; it does not replace InfluxDB. Grafana visualizes
stored records; the separate publisher sends MQTT commands. The MCU has no
dependency on Docker or the database protocol. The ingestion outbox isolates
short database outages. All raw lwIP calls run in one task, allowing its `NO_SYS`
port to coexist safely with FreeRTOS without cross-task TCP callbacks.

## Hardware and implementation order

1. Read the complete seven-page assignment and inspect the empty project folder.
2. Inspect the adjacent earlier project and the official HW1.1 schematic. Reuse
   only applicable HAL, LCD, FreeRTOS and transport code with attribution.
3. Establish and build a custom Spark PlatformIO configuration and board-check
   image. Back up/verify the original 1 MiB application flash before upload.
4. Run real board-check heartbeats, then integrate climate/light/proximity and
   six-axis motion acquisition. Enable the previously disabled gyroscope.
5. Add task queues, local priority, matrix DMA, IR/card diagnostics, RTC and MQTT.
6. Diagnose the RW007's initial empty SPI response and add a bounded retry. Observe
   the module's real firmware version without claiming Wi-Fi association.
7. Prepare Mosquitto ACLs, ingestion, InfluxDB/Grafana provisioning, a command tool
   and reliability collector. Execute software tests and record actual board logs.

See [hardware inventory](hardware.md) for every fitted/available interface, pins,
observed module IDs, exclusions and accessory limitations. Hardware-specific
changes preserve the requirement to use HAL/LL + FreeRTOS + PlatformIO. There is
no Arduino or substitute RTOS.

## Task design

| Task | Priority | Stack (32-bit words) | Scheduling / responsibility |
| --- | ---: | ---: | --- |
| control | 3 | 1024 | 20 ms `vTaskDelayUntil`; debounce, validate expiry/replay/local lock, actuate, queue ACK, heartbeat |
| sensors | 2 | 768 | 250 ms `vTaskDelayUntil`; IMU each cycle; climate/light every eighth cycle (2 s) |
| network | 1 | 1280 | Poll at 3 ms during LAN operation; exclusive raw lwIP/SPI ownership; 5 s MQTT publication and bounded retries |
| display | 1 | 768 | Approximately 2 s plus render/log time; LCD, matrix DMA and serial health |
| idle | 0 | 128 | MCU sleep through idle hook |

The sample queue has one copied item and overwrite semantics: display and network
peek at a consistent latest snapshot. Command and ACK queues have eight copied
items each. Full queues are counted; an output is not changed if its ACK cannot be
queued. The network status queue also holds one latest item. UART uses a mutex;
the control task does not print blocking serial messages. The display task drives
the matrix using DMA, preserving bit timing despite task preemption. An IR ISR
only increments a counter. No task shares an unprotected I²C transaction.

FreeRTOS allocates 28 KiB of heap (`heap_4`) and checks allocation/stack overflow.
Serial reports minimum free heap, sensor/control stack high-water marks and worst
control lateness. Logs are runtime evidence, not a formal worst-case timing proof.
The low-priority network task can wait for association or transport timeouts while
higher-priority sensing/control continue. AHT conversion sleeps rather than
busy-waits. Microsecond GPIO-I²C bit timing necessarily uses a bounded timer loop.

## Data, control and monitoring

The [protocol specification](protocol.md) defines topics, units, masks, timestamps,
schema and retry behavior. A 5-second report carries the most recent snapshot and
cumulative motion-event count. Climate/light sampling at 2 seconds suits slowly
changing desk conditions. Motion at 250 ms is adequate for deliberate board
movement, not vibration analysis. Network outages lose device snapshots because
no durable MCU spool is implemented; the host outbox protects already received
records when InfluxDB is temporarily unavailable.

The dashboard has 17 panels, covering climate, light/proximity, all motion axes,
motion events, validity, connectivity, data age, last receipt, requested versus
actual output, local override, heap and fault counts. Its selectable time range
defaults to the last 30 minutes. Color thresholds indicate temperature/humidity,
movement and stale data. This satisfies a threshold/event indicator design; no
external alert notification delivery is claimed.

Actual output is read back from GPIO after actuation. That confirms register/pin
state, not that the LED is visibly illuminated; photographs and observation are
still required. Local buttons override remote requests for ten seconds. Boot-ID
and expiry checks prevent stale cross-boot commands, while broker accounts/ACLs
provide authorization. The report does not describe unencrypted lab MQTT as TLS.

## Results and limitations

The [verification matrix](verification.md) separates passed build/software checks,
actual serial observations and unperformed tests. The board-check image produced
500 ms heartbeats. Application logs reported all four validity groups (`0f`),
about 30.0 °C and 79.5% RH, changing proximity counts, gyro values and a stable
but suspicious Z acceleration around 1.52 g. These are observations from one
setup; no external reference calibration was performed.

ST7789 LCD ID, ICM identity/configuration, RW007 firmware and SPI flash JEDEC were
read on the actual board. Matrix DMA completed. No SD card was detected. The
service unit tests and emulated Cortex-M4 model tests passed. Docker containers
were not started; no end-to-end MQTT, database, dashboard, recovery, 30-minute or
ten-command reliability pass is asserted.

## Required final evidence

- Complete author/group/section and the instructor's submission details.
- Record physical changes for each sensor, output/input/module and attach photos.
- Investigate acceleration calibration and demonstrate changing light readings.
- Configure local Wi-Fi, start Docker services, and prove telemetry → InfluxDB →
  Grafana with matching timestamps and values.
- Observe two remote output changes, invalid-command rejection and local override.
- Run ten command trials and report min/median/max, failures and visual evidence.
- Run for at least 30 minutes; report expected/received/missing messages, resets,
  faults, task health and disconnect/reconnect behavior.
- Attach upload/build logs, actual screenshots and tested exclusions. Do not
  replace missing data with illustrative samples or mark pending cases passed.

Dependencies and borrowed code are listed in [sources](sources.md).
