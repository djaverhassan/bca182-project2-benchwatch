#pragma once
#include <stdbool.h>
#include <stdint.h>
void peripherals_init(void);
bool matrix_status(bool alarm);
uint32_t ir_edges(void);
bool card_present(void);
bool rtc_seconds(uint32_t *seconds);
