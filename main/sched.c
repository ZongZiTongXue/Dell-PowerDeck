#include "sched.h"

#include <string.h>
#include <math.h>
#include <stdatomic.h>
#include <time.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "psu_ctrl.h"
#include "pmbus.h"
#include "settings.h"
#include "wifi_mgr.h"

static const char *TAG = "sched";

static uint32_t s_last_ms;
static uint32_t s_period_last_min[MAX_PERIOD_TASKS];
static uint32_t s_period_id[MAX_PERIOD_TASKS];
static atomic_bool s_tasks_changed;
static uint32_t s_cond_since_ms[MAX_COND_TASKS];
static bool s_cond_fired[MAX_COND_TASKS];

static volatile bool s_cd_active;
static volatile uint32_t s_cd_remaining;
static portMUX_TYPE s_cd_mux = portMUX_INITIALIZER_UNLOCKED;

void sched_init(void)
{
    memset(s_period_last_min, 0, sizeof(s_period_last_min));
    memset(s_cond_since_ms, 0, sizeof(s_cond_since_ms));
    memset(s_cond_fired, 0, sizeof(s_cond_fired));
    s_last_ms = 0;
}

void sched_notify_tasks_changed(void)
{
    s_tasks_changed = true;
}

void sched_countdown_set(uint32_t seconds)
{
    taskENTER_CRITICAL(&s_cd_mux);
    s_cd_remaining = seconds;
    s_cd_active = (seconds > 0);
    taskEXIT_CRITICAL(&s_cd_mux);
    ESP_LOGI(TAG, "countdown shutdown set: %lu s", (unsigned long)seconds);
}

void sched_countdown_cancel(void)
{
    taskENTER_CRITICAL(&s_cd_mux);
    s_cd_active = false;
    s_cd_remaining = 0;
    taskEXIT_CRITICAL(&s_cd_mux);
    ESP_LOGI(TAG, "countdown shutdown cancelled");
}

void sched_countdown_get(bool *active, uint32_t *remaining)
{
    taskENTER_CRITICAL(&s_cd_mux);
    bool a = s_cd_active;
    uint32_t r = s_cd_remaining;
    taskEXIT_CRITICAL(&s_cd_mux);
    if (active) *active = a;
    if (remaining) *remaining = r;
}

static bool repeat_matches(uint8_t repeat, uint8_t weekdays, const struct tm *tm)
{
    switch (repeat) {
    case PREPEAT_DAILY:
        return true;
    case PREPEAT_WEEKLY:
        return (weekdays & (1u << tm->tm_wday)) != 0;
    case PREPEAT_ONCE:
    default:
        return true;
    }
}

/* returns true if the task should be disabled after this firing */
static bool fire_period_task(period_task_t *tk)
{
    if (tk->type == PTASK_ON) {
        ESP_LOGI(TAG, "task #%lu: TIMER_ON -> power ON", (unsigned long)tk->id);
        psu_ctrl_post_on();
    } else if (tk->type == PTASK_OFF) {
        ESP_LOGI(TAG, "task #%lu: TIMER_OFF -> power OFF", (unsigned long)tk->id);
        psu_ctrl_post_off();
    }
    if (tk->repeat == PREPEAT_ONCE) {
        tk->fired = true;
        tk->enabled = false;
        return true;
    }
    return false;
}

static float condition_value(const cond_task_t *ct, const pmbus_data_t *pm)
{
    if (ct->domain == CDOM_INPUT) return pm->val[ct->quantity == CQUANT_CURRENT ? IIN : PIN_W];
    if (ct->domain == CDOM_OUTPUT) return pm->val[ct->quantity == CQUANT_CURRENT ? IOUT : POUT];
    if (ct->quantity == 1) return pm->val[TEMP1];
    if (ct->quantity == 2) return pm->val[TEMP2];
    if (ct->quantity == 3) return pm->val[TEMP3];
    float sum = 0;
    int count = 0;
    for (int i = TEMP1; i <= TEMP3; i++) {
        if (isfinite(pm->val[i])) {
            sum += pm->val[i];
            count++;
        }
    }
    return count ? sum / count : NAN;
}

void sched_tick(uint32_t now_ms, const pmbus_data_t *pm, bool psu_on)
{
    uint32_t elapsed = (now_ms - s_last_ms) / 1000u;
    if (!elapsed) return;
    s_last_ms += elapsed * 1000u;

    /* ---------- countdown auto shutdown ---------- */
    bool fire_cd = false;
    taskENTER_CRITICAL(&s_cd_mux);
    if (s_cd_active) {
        if (s_cd_remaining > elapsed) {
            s_cd_remaining -= elapsed;
        } else {
            s_cd_remaining = 0;
            s_cd_active = false;
            fire_cd = true;
        }
    }
    taskEXIT_CRITICAL(&s_cd_mux);
    if (fire_cd) {
        ESP_LOGI(TAG, "countdown reached 0 -> power OFF");
        psu_ctrl_post_off();
    }

    /* ---------- time based tasks ---------- */
    time_t t = time(NULL);
    struct tm tm_now;
    localtime_r(&t, &tm_now);
    bool time_valid = wifi_mgr_clock_ready() && (tm_now.tm_year + 1900) >= 2024;
    uint32_t min_key = (uint32_t)(t / 60);

    if (!settings_lock()) return;
    if (atomic_exchange(&s_tasks_changed, false)) {
        memset(s_cond_since_ms, 0, sizeof(s_cond_since_ms));
        memset(s_cond_fired, 0, sizeof(s_cond_fired));
    }
    /* ---------- condition tasks ---------- */
    if (psu_on && pm && pm->online) {
        for (int i = 0; i < MAX_COND_TASKS; i++) {
            app_settings_t *cfg = settings_get();
            if (i >= cfg->cond_count) {
                s_cond_since_ms[i] = 0;
                s_cond_fired[i] = false;
                continue;
            }
            cond_task_t *ct = &cfg->cond_tasks[i];
            if (!ct->enabled) {
                s_cond_since_ms[i] = 0;
                s_cond_fired[i] = false;
                continue;
            }
            float v = condition_value(ct, pm);
            bool met =
                isfinite(v) && ((ct->compare == CCMP_GE) ? (v >= ct->threshold) : (v <= ct->threshold));
            if (ct->action == CACTION_FAN) {
                if (met && !s_cond_fired[i]) {
                    esp_err_t fan_err = pmbus_write_fan_percent(ct->fan_percent);
                    s_cond_fired[i] = fan_err == ESP_OK;
                    ESP_LOGI(TAG, "condition task #%lu fan %.2f -> %u%% (%s)", (unsigned long)ct->id, v,
                             (unsigned)ct->fan_percent, esp_err_to_name(fan_err));
                } else if (!met && s_cond_fired[i]) {
                    esp_err_t fan_err = pmbus_write_fan_percent(0);
                    s_cond_fired[i] = false;
                    ESP_LOGI(TAG, "condition task #%lu cleared -> system fan auto (%s)",
                             (unsigned long)ct->id, esp_err_to_name(fan_err));
                }
                continue;
            }
            if (!met) {
                s_cond_since_ms[i] = 0;
                s_cond_fired[i] = false;
                continue;
            }
            if (s_cond_fired[i]) continue;
            if (s_cond_since_ms[i] == 0) {
                s_cond_since_ms[i] = now_ms;
                ESP_LOGI(TAG, "condition task #%lu satisfied (%.2f, sustained timer started)",
                         (unsigned long)ct->id, v);
            }
            if ((now_ms - s_cond_since_ms[i]) >= (uint32_t)ct->minutes * 60000u) {
                s_cond_fired[i] = true;
                ESP_LOGI(TAG, "condition task #%lu held for %u min -> power OFF", (unsigned long)ct->id,
                         (unsigned)ct->minutes);
                psu_ctrl_post_off();
            }
        }
    } else {
        memset(s_cond_since_ms, 0, sizeof(s_cond_since_ms));
        memset(s_cond_fired, 0, sizeof(s_cond_fired));
    }

    if (time_valid && !psu_maintenance()) {
        app_settings_t *cfg = settings_get();
        bool dirty = false;
        for (int i = 0; i < cfg->period_count; i++) {
            period_task_t *tk = &cfg->period_tasks[i];
            if (s_period_id[i] != tk->id) {
                s_period_id[i] = tk->id;
                s_period_last_min[i] = 0;
            }
            if (!tk->enabled || (tk->type != PTASK_PERIOD && tk->fired)) {
                continue;
            }
            if (s_period_last_min[i] == min_key) {
                continue; /* already handled this minute */
            }

            bool start_match = (tm_now.tm_hour == tk->start_hour && tm_now.tm_min == tk->start_minute);
            bool end_match = (tk->type == PTASK_PERIOD && tm_now.tm_hour == tk->end_hour &&
                              tm_now.tm_min == tk->end_minute);

            struct tm day = tm_now;
            if (end_match && (tk->start_hour * 60 + tk->start_minute > tk->end_hour * 60 + tk->end_minute))
                day.tm_wday = (day.tm_wday + 6) % 7;
            if (!repeat_matches(tk->repeat, tk->weekdays, &day)) continue;
            if (tk->type == PTASK_PERIOD) {
                if (start_match && end_match) {
                    continue; /* zero-length period is ignored */
                }
                if (start_match) {
                    if (tk->repeat == PREPEAT_ONCE) {
                        if (tk->fired) continue;
                        tk->fired = true; // Persist that this one-shot interval has started.
                        dirty = true;
                    }
                    s_period_last_min[i] = min_key;
                    ESP_LOGI(TAG, "task #%lu: PERIOD start -> power ON", (unsigned long)tk->id);
                    psu_ctrl_post_on();
                } else if (end_match) {
                    if (tk->repeat == PREPEAT_ONCE && !tk->fired) continue;
                    s_period_last_min[i] = min_key;
                    ESP_LOGI(TAG, "task #%lu: PERIOD end -> power OFF", (unsigned long)tk->id);
                    psu_ctrl_post_off();
                    if (tk->repeat == PREPEAT_ONCE) {
                        tk->fired = true;
                        tk->enabled = false;
                        dirty = true;
                    }
                }
            } else if (start_match) {
                s_period_last_min[i] = min_key;
                if (fire_period_task(tk)) {
                    dirty = true;
                }
            }
        }
        if (dirty) {
            settings_save();
        }
    }
    settings_unlock();
}
