#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "pmbus.h"

void sched_init(void);
/* Call from the main loop; internally acts once per second. */
void sched_tick(uint32_t now_ms, const pmbus_data_t *pm, bool psu_on);
/* Reset condition timers / one-shot guards after the task list changed. */
void sched_notify_tasks_changed(void);

// Caller holds settings_lock for these operations. Manual override lasts one output session.
typedef struct {
    int sent; // -1 = no acknowledged command in this session
    bool manual, rule, failed, no_sensor, standby;
} fan_status_t;
fan_status_t sched_fan_status(void);
esp_err_t sched_fan_manual(uint8_t percent);
void sched_fan_resume(void);
esp_err_t sched_fan_standby(uint8_t percent);

/* Countdown auto-shutdown (thread safe: web handler may call these) */
shutdown_t sched_next_shutdown(void);
void sched_countdown_set(uint32_t seconds);
void sched_countdown_cancel(void);
void sched_countdown_get(bool *active, uint32_t *remaining);
