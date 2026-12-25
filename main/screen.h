#pragma once
#include "telemetry.h"
#include "startup.h"
#include "system_info.h"
#include "u8g2.h"

typedef struct {
    pmbus_data_t pm;
    system_info_t sys;
    deck_settings_t cfg;
    page_order_t order;
    psu_state_t state;
    bool ac_ok, pwr_ok, popup, updating, ap_disabled, ap_requested;
    uint8_t page, hold, progress;
    boot_phase_t boot;
    uint8_t saver, recovery; // 255 waits for AC, 1..60 counts down
    uint32_t idle_ms, output_seconds, limit_seconds;
    uint32_t elapsed, alarm;
    char sta_ip[16], ap_ip[16], ssid[33];
} screen_t;

void screen_duration(char out[24], uint32_t seconds);
uint8_t screen_step(const screen_t *s, int dir);
void screen_draw(u8g2_t *g, const screen_t *s);
