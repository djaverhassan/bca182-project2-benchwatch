# Sources and attribution

- Assignment: user-provided `BCA182 - Project 2.pdf` (seven pages), read locally.
  Not redistributed. Task order and acceptance requirements summarized in
  `requirements.md`.
- Spark HW1.1 schematic: [RT-Thread official PDF](https://www.rt-thread.org/document/site/rt-thread-version/rt-thread-standard/hw-board/spark-1/SCH_Spark-1_V1_0.pdf).
  MCU/peripheral and RW007 sheets were visually inspected.
- HAL board, LCD/font, console, FreeRTOS setup, AHT GPIO bus and preliminary radio
  framing adapted from the owner's adjacent `project1/firmware`. That work cites
  the earlier BCA182 Lab 2 MP3-player archive as the board initialization source.
  This project does not change that adjacent folder.
- LCD initialization/font originally from [RT-Thread Spark BSP](https://github.com/RT-Thread/rt-thread/tree/master/bsp/stm32/stm32f407-rt-spark/board/ports/lcd).
  Existing copyright/license notices retained in source. No RT-Thread runtime is
  linked. Retain Apache-2.0 notices for adapted material.
- RW007 protocol and reference implementation:
  [RT-Thread-packages/rw007](https://github.com/RT-Thread-packages/rw007),
  `inc/spi_wifi_rw007.h`, `src/spi_wifi_rw007.c`, STM32 port examples. HAL adaptation
  uses explicit little-endian framing rather than copied RT-Thread structures.
  Bounded retry for the first empty response was verified on this physical module.
- [AHT21 datasheet](https://asairsensors.com/wp-content/uploads/2021/09/Data-Sheet-AHT21-Humidity-and-Temperature-Sensor-ASAIR-V1.0.03.pdf),
  [AP3216C datasheet](https://openhacks.com/uploadsproductos/datasheet_my.pdf),
  [ICM20608 register map](https://invensense.tdk.com/wp-content/uploads/2015/03/RM-000030-v1.0.pdf).
  Fixed-point conversion and validation live in `model.c`; software fixtures are
  clearly separate from live readings.
- FreeRTOS Kernel 11.1.0, ARM_CM4F port and heap_4:
  [upstream](https://github.com/FreeRTOS/FreeRTOS-Kernel/tree/V11.1.0), MIT license
  included under `firmware/lib/FreeRTOS-Kernel/LICENSE.md`.
- STM32CubeF4 1.28.3 and bundled lwIP supplied by PlatformIO ST STM32 20.0.0.
  [PlatformIO STM32Cube](https://docs.platformio.org/en/latest/frameworks/stm32cube.html),
  [lwIP MQTT API](https://www.nongnu.org/lwip/2_1_x/group__mqtt.html).
  Their original licenses remain in downloaded packages; they are not copied into
  this repository. Build script includes the bundled lwIP MQTT source explicitly.
- [Eclipse Paho Python](https://github.com/eclipse-paho/paho.mqtt.python),
  [InfluxDB Python client](https://github.com/influxdata/influxdb-client-python),
  [Mosquitto](https://mosquitto.org/), [InfluxDB 2](https://docs.influxdata.com/influxdb/v2/),
  [Grafana](https://grafana.com/docs/grafana/latest/).
  Host dependency pins are in `services/requirements.txt`; container image tags in
  `stack/compose.yaml`. Tags are selected reproducible baselines, not a claim that
  these are the latest security releases. Docker execution is pending.
- C software test execution uses [Unicorn Engine](https://www.unicorn-engine.org/).
  Emulated code tests do not count as board, broker or database integration tests.

New application/control/schema/service/tooling code was prepared with AI
assistance. Students should understand and explain the implementation and report
the actual measured results; code generation does not replace a working demo.
