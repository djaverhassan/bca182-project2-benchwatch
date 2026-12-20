# Hardware inventory — Spark-1 HW1.1

The owner confirmed **HW1.1** on 2026-12-20 and authorized a backup and upload.
The official [HW1.1 schematic](https://www.rt-thread.org/document/site/rt-thread-version/rt-thread-standard/hw-board/spark-1/SCH_Spark-1_V1_0.pdf)
was checked, including its MCU pin-map and radio sheets. ST-LINK identified a
Cortex-M4 STM32F4 at approximately 3.24 V. The custom board definition selects
STM32F407ZGT6, 1 MiB internal flash, 128 KiB main SRAM; separate 64 KiB CCM is
unused. HSE is 8 MHz; SYSCLK 168 MHz; APB1 42 MHz, APB2 84 MHz. FPU hard-float
flags apply to the whole build. ST's STM32F407 startup/linker files are supplied
by PlatformIO. USART1 is 115200 8N1.

| Fitted module / interface | Pins / bus | Integration and evidence |
| --- | --- | --- |
| AHT21, address 0x38 | PE0 SCL, PE1 SDA; GPIO I²C with TIM6 timing | 2 s climate acquisition, CRC validation. Valid readings observed. PDF says AHT10; this board uses the AHT21-compatible driver. |
| AP3216C, 0x1E | PF1 SCL / PF0 SDA, I²C2 100 kHz | 2 s light/proximity; range 0 nominal 0.35 lx/count; IR-overflow invalidation. Proximity changes observed; light remained zero in initial capture, controlled illumination pending. |
| ICM20608-G, 0x68 | Same I²C2; interrupt PG12 inventoried, polling used | WHO_AM_I=AF; accel ±2 g, gyro ±250 °/s, 250 ms acquisition. Configuration readback 00/00, all axes powered. Stationary Z ≈1.52 g requires calibration/bench investigation, not silently corrected. |
| ST7789v3 LCD | FSMC NE3 PG10, A18 PD13, PD4 NOE, PD5 NWE; D0–7 PD14/15/0/1 and PE7–10; reset PD3, backlight PF9 | ID 0x81B3 observed, direct text/rectangles, no framebuffer. Visual confirmation pending owner response. |
| Red / blue LEDs | PF12 / PF11, active low | Remote/local red indicator and blue heartbeat. ACK reports GPIO readback, not optical sensing. |
| Green/power indicator | Schematic shows indicator; no independent MCU green GPIO on this pin sheet | Power indication, not falsely mapped as a third MCU LED. RGB feedback supplied by matrix. |
| 19 SK6805 RGB matrix pixels | PA7 data, PF2 active-low enable | TIM1 update + DMA2 stream5/channel6 BSRR waveform. Low brightness green/red status. DMA completion observed; colors require visual verification. |
| LEFT / RIGHT / DOWN / UP | PC0 / PC4 / PC1 / PC5, active low | LEFT off, RIGHT toggle with debounce and 10 s override; UP/DOWN diagnostic states. |
| Reset, power switch | NRST, board power circuitry | Reset/reboot observed via ST-LINK; manual switch test pending. |
| Passive buzzer | PB0, TIM3_CH3 | 2 kHz hardware PWM, 100 ms motion-event tone. Audible evidence pending. |
| IR receiver IRM-H638T | PF8 / EXTI8 | Falling-edge counter in serial; no IR handset supplied/confirmed. Protocol decoding not implemented; receiver stimulus test pending. |
| IR emitter | PB1 | Held inactive. No remote target supplied; transmit protocol excluded from scenario, not claimed tested. |
| RW007 Wi-Fi | SPI2 PB13 SCK, PC2 MISO, PC3 MOSI; PF10 CS; PG15 reset, PG11 IRQ | Own HAL transport and lwIP, no RT-Thread runtime. Version `RW007_2.1.0-a7a0d089-57` read. First empty SPI header requires retry. Association/data transfer pending local credentials and broker. |
| SPI NOR | Shared SPI2, PB12 CS | JEDEC `EF4017` observed (Winbond 64-Mbit / 8 MiB family), versus schematic W25Q128. Read-only identification; existing flash contents preserved. No write/buffering claimed. |
| RTC / crystal / battery holder | LSE 32.768 kHz, PC14/15, VBAT/CR1220 holder | LSE-backed unsynchronized time-of-day counter; telemetry uses monotonic uptime and host receipt UTC. Battery fitted/persistence across total power loss not confirmed. |
| microSD slot | PC8–11 data, PC12 clock, PD2 command, PF3 card detect | No card detected. No filesystem/media test or onboard offline spool claimed. |
| ES8388 audio codec / microphone / audio jack | I²C2 0x10; I²S3 PA15 WS, PB3 clock, PB5 TX, PB4 RX, PC7 MCLK | Inventoried from schematic. Audio is outside this equipment-condition scenario; no microphone capture or codec driver claimed. Instructor should confirm exclusion if interpreting all fitted sensors to include microphone. |
| USART1 and ST-LINK USB-DBG | PA9 TX / PA10 RX; PA13 SWDIO / PA14 SWCLK | Actual upload, verify, reset and serial logging performed on COM4. |
| USB device connector | PA11/12 | Inventoried; not selected as network transport. |
| CAN / RS485 / PMOD / external LED connector | CAN PB8/9; RS485 PG14 TX, PG9 RX, PG8 enable; expansion pins per schematic; LED extension PC6 | Inventoried, unused external buses. No external transceiver loopback/accessory evidence claimed. |

## Ownership and timing

The sensor task exclusively owns both sensor buses. Network exclusively owns SPI2
and raw lwIP; NOR identification occurs there before radio command traffic.
Only the display task uses FSMC and matrix DMA after startup. The control task
owns red LED/buzzer writes. IR ISR only increments a counter. TIM3 (buzzer), TIM6
(I²C edge timing) and TIM1/DMA2 (matrix) are distinct. SysTick serves HAL and
FreeRTOS at 1 kHz; SVC/PendSV use ARM_CM4F handlers.

Recheck the actual PCB/accessories before adding drivers. These observations are
not a blanket claim that every fitted module was fully demonstrated.
