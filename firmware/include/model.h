#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { CLIMATE=1, LIGHT=2, PROXIMITY=4, MOTION=8, ALL_READINGS=15 };
typedef struct {
    uint32_t ms, sequence, motion_events;
    uint8_t valid;
    int16_t temp_dC, x_mg, y_mg, z_mg;
    int16_t gx_dps10, gy_dps10, gz_dps10;
    uint16_t humidity_dPct, lux, proximity;
    bool moved;
} Sample;
typedef struct {
    char id[33], boot[17];
    uint32_t expires_ms;
    bool on;
} Command;
typedef struct {
    char id[33];
    bool accepted, on;
    uint32_t ms;
    const char *reason;
} Ack;
bool decode_aht(Sample *s, const uint8_t *frame, bool crc_present);
void decode_ap3216(Sample *s, const uint8_t frame[4]);
void decode_icm(Sample *s, const uint8_t frame[14]);
bool parse_command(const char *data, size_t length, Command *command);
bool command_fresh(const Command *c, const char *boot, uint32_t now);
