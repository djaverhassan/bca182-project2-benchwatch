# Assignment analysis

Source: supplied **BCA182 - Project 2.pdf**, seven pages, read on 2026-12-20.
The PDF is the assignment specification, not proof that hardware tests have occurred.

The PDF requires meaningful Git commits and documentation (pages 6–7). It does
**not** require a branch for each step. Development uses `main` with milestone
commits. The original course PDF is not redistributed.

## Ordered work and acceptance

1. Inspect Spark PCB revision, STM32F407ZGT6 marking, fitted parts, power and pins.
   Compare the HW1.1 schematic with the physical board before uploading.
2. Establish a PlatformIO `stm32cube` build with FreeRTOS ARM_CM4F, correct
   startup/linker, 8 MHz crystal and 168 MHz clock. Run the bring-up image first.
3. Test environmental, light/proximity and all six IMU axes independently.
4. Integrate concurrent sampling, local control, LCD and onboard RW007 Wi-Fi.
5. Publish MQTT telemetry and status, validate authorized commands, acknowledge
   actual output state, and recover from broker/Wi-Fi failure.
6. Validate and persist device data in InfluxDB; visualize it in Grafana.
7. Execute the verification matrix, 30-minute run and ten command-response trials.
8. Complete the report and attach real photographs, logs and screenshots.

| PDF requirement | Project artifact / acceptance evidence |
| --- | --- |
| Original scenario, architecture | `docs/report.md`: BenchWatch equipment-condition monitor |
| Complete onboard inventory | `docs/hardware.md`, physical revision confirmation |
| AHT10 (or fitted equivalent), AP3216C, ICM20608 | HAL drivers; valid changing readings, including gyro |
| PlatformIO, HAL/LL, FreeRTOS; no Arduino/RT-Thread runtime | `firmware/platformio.ini`, kernel, custom board manifest |
| Task scheduling and synchronization | Queued samples/commands, documented priorities and stacks |
| Onboard Wi-Fi and MQTT | RW007 SPI transport, lwIP MQTT, reconnect and broker ACLs |
| Two commands, local input, truthful ACK | ON/OFF red indicator; local button priority |
| Real timestamps and InfluxDB | Host receipt UTC plus device uptime/sequence; validated ingestion |
| Grafana views | Climate, light/proximity, motion/events, connectivity/freshness, requested/actual state |
| Threshold/event indication | Motion/tilt and environmental threshold panels |
| Recovery and concurrency | Physical disconnect/reconnect tests, task diagnostics |
| 30 minutes and 10 latency trials | Evidence collector, observed results and missing-message counts |
| Reproducible repository and report | README, source attribution, setup and test instructions |

## Known starting conditions

`proj2` was empty. Adjacent `project1` contains useful HAL board/LCD code,
FreeRTOS and a provisional RW007/lwIP transport. It is left unchanged. Its
accelerometer-only configuration and application are insufficient for Project 2.
Existing source is reusable implementation material, not physical validation.

HW1.1 documentation names **AHT21**, whereas the assignment names AHT10. The
driver selection must be explicit and checked against the fitted part. Do not
silently label one device as the other. Board attachment/revision confirmation,
live networking credentials and actual bench evidence remain required.
