#pragma once
#include "telemetry.h"
#include "events.h"
#include "startup.h"
#include "system_info.h"
#include "u8g2.h"

typedef struct {
    pmbus_data_t pm;
    system_info_t sys;
    char uuid[33];
    deck_settings_t cfg;
    page_order_t order;
    psu_state_t state;
    maintenance_t maintenance;
    bool ac_ok, pwr_ok, popup, ap_disabled, ap_requested;
    uint8_t page, hold, progress;
    boot_phase_t boot;
    uint8_t animation_frame;
    uint8_t saver, recovery; // 255 waits for a prerequisite, 1..60 counts down
    const char *recovery_wait; // static interlock message
    uint32_t idle_ms, output_seconds, saver_seed;
    shutdown_t shutdown;
    uint32_t elapsed, alarm, now_ms;
    alarm_cursor_t alerts;
    char sta_ip[16], ap_ip[16], ssid[33]; // Name of the interface shown on the network page
    bool sta_enabled, network_started, wifi_notice;
    event_t event;
} screen_t;

enum { CAT_FRAMES = 30, CAT_DELAY_MS = 30 };
static inline bool cat_saver(uint8_t mode) { return mode >= SAVER_DRIFT && mode <= SAVER_ROAM; }
static inline uint32_t screen_idle_delay(const screen_t *s)
{
    return (s->state == PSU_STATE_ON ? s->cfg.saver_on_s : s->cfg.saver_s) * 1000u;
}
uint8_t screen_idle_mode(const screen_t *s, bool input);
void screen_duration(char out[24], uint32_t seconds);
uint8_t screen_step(const screen_t *s, int dir);
void screen_draw(u8g2_t *g, const screen_t *s);
