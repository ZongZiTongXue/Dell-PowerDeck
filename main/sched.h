#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "pmbus.h"

void sched_init(void);
/* Call from the main loop; internally acts once per second. */
void sched_tick(uint32_t now_ms, const pmbus_data_t *pm, bool psu_on);
/* Reset condition timers / one-shot guards after the task list changed. */
void sched_notify_tasks_changed(void);

/* Countdown auto-shutdown (thread safe: web handler may call these) */
void sched_countdown_set(uint32_t seconds);
void sched_countdown_cancel(void);
void sched_countdown_get(bool *active, uint32_t *remaining);
