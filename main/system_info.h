#pragma once
#include <stdint.h>

typedef struct {
    uint32_t uptime, free_heap, temp_seq;
    uint32_t temp_count;
    float chip_temp, chip_min, chip_max, chip_mean;
    const char *chip, *version, *date, *time, *idf;
} system_info_t;

const char *system_reset_reason(void);
void system_info_init(void);
void system_info_tick(uint32_t now);
system_info_t system_info_get(void);
