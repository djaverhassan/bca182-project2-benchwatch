#pragma once
#include "model.h"
#include "FreeRTOS.h"
#include "queue.h"
extern QueueHandle_t sample_queue, command_queue, ack_queue;
extern char boot_id[17];
extern volatile uint32_t command_drops, sensor_cycles, control_late_ms;
bool app_output(void);
bool app_local_lock(void);
void messaging_init(void);
void messaging_poll(bool ip_ready);
void messaging_stop(void);
