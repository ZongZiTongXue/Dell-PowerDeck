#include "sched.h"
#include "events.h"
#include "system_info.h"

#include <string.h>
#include <math.h>
#include <stdatomic.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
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
static int64_t s_cd_deadline_us;
static shutdown_t s_schedule; // protected by s_cd_mux, shared with HTTP readers
static portMUX_TYPE s_cd_mux = portMUX_INITIALIZER_UNLOCKED;

static fan_status_t fan = {.sent = -1};
static bool release_pending;
static uint32_t retry_at;
static int manual_target;
static int last_rule = -1;
// A standby command is sent once. The running policy takes over on the next output session.
esp_err_t sched_fan_standby(uint8_t percent)
{
    esp_err_t err = pmbus_write_standby_fan(percent);
    if (err == ESP_OK) {
        fan = (fan_status_t){.sent = percent, .standby = true};
        release_pending = percent != 0;
        last_rule = -1;
    }
    return err;
}

fan_status_t sched_fan_status(void) { return fan; }

static esp_err_t send_target(int target)
{
    esp_err_t err = pmbus_write_fan_percent((uint8_t)target);
    fan.failed = err != ESP_OK;
    if (!fan.failed) {
        fan.sent = target;
        release_pending = target > 0;
    }
    return err;
}

esp_err_t sched_fan_manual(uint8_t percent)
{
    if (fan.rule) return ESP_ERR_INVALID_STATE;
    esp_err_t err = send_target(percent);
    if (err == ESP_OK) {
        fan.standby = false;
        manual_target = percent;
        fan.manual = true;
        fan.no_sensor = false;
    }
    return err;
}

void sched_fan_resume(void)
{
    if (fan.standby) return;
    fan.manual = false;
    fan.failed = false;
    fan.sent = -1;
}

static int curve_percent(const cooling_t *c, const pmbus_data_t *pm)
{
    float t = NAN;
    for (int i = 0; i < 3; i++) {
        if (c->source && c->source != i + 1) continue;
        float v = pm->val[TEMP1 + i];
        if (isfinite(v) && (!isfinite(t) || v > t)) t = v;
    }
    if (!isfinite(t)) return -1;
    if (t <= c->temp[0]) return c->speed[0];
    for (int i = 1; i < COOL_POINTS; ++i) {
        if (t > c->temp[i]) continue;
        float f = (t - c->temp[i-1]) / (c->temp[i] - c->temp[i-1]);
        return (int)lroundf(c->speed[i-1] + f * (c->speed[i] - c->speed[i-1]));
    }
    return c->speed[COOL_POINTS - 1];
}

// Resolve all matched rules once. Removing a rule restores the underlying policy.
static void fan_tick(uint32_t now, const pmbus_data_t *pm, bool on, int rule)
{
    if (!on) {
        if (!fan.standby || psu_ctrl_state() != PSU_STATE_OFF) fan = (fan_status_t){.sent = -1};
        last_rule = -1;
        return;
    }
    if (fan.standby) fan = (fan_status_t){.sent = -1};
    if (!pm || !pm->online || !psu_ctrl_pwr_ok() || psu_maintenance()) {
        fan.sent = -1; // re-apply after bus recovery
        fan.rule = false;
        fan.no_sensor = false;
        return;
    }
    const cooling_t *c = cooling_get();
    bool curve = !fan.manual && c->mode == COOL_CURVE;
    int target = fan.manual ? manual_target : curve ? curve_percent(c, pm) :
                 c->mode == COOL_FIXED ? c->fixed : 0;
    fan.no_sensor = target < 0;
    fan.rule = rule >= 0;
    if (fan.no_sensor || rule == 0) target = 0;
    else if (rule > target) target = rule;
    // Do not touch an automatic PSU until we need to return a previous override.
    if (!target && !release_pending && !fan.manual && rule < 0) {
        fan.failed = false;
        last_rule = rule;
        return;
    }
    if (fan.failed && (int32_t)(now - retry_at) < 0) return;
    if (!fan.failed && (target == fan.sent ||
        (curve && rule == last_rule && target > 0 && target == fan.sent - 1))) return;
    if (send_target(target) == ESP_OK) last_rule = rule;
    else retry_at = now + 5000u;
}

void sched_init(void)
{
    memset(s_period_last_min, 0, sizeof(s_period_last_min));
    memset(s_cond_since_ms, 0, sizeof(s_cond_since_ms));
    memset(s_cond_fired, 0, sizeof(s_cond_fired));
    s_schedule = (shutdown_t){0};
    s_last_ms = 0;
}

void sched_notify_tasks_changed(void)
{
    s_tasks_changed = true;
}

void sched_countdown_set(uint32_t seconds)
{
    taskENTER_CRITICAL(&s_cd_mux);
    s_cd_deadline_us = esp_timer_get_time() + (int64_t)seconds * 1000000;
    s_cd_active = (seconds > 0);
    taskEXIT_CRITICAL(&s_cd_mux);
    ESP_LOGI(TAG, "countdown shutdown set: %lu s", (unsigned long)seconds);
}

void sched_countdown_cancel(void)
{
    taskENTER_CRITICAL(&s_cd_mux);
    s_cd_active = false;
    s_cd_deadline_us = 0;
    taskEXIT_CRITICAL(&s_cd_mux);
    ESP_LOGI(TAG, "countdown shutdown cancelled");
}

void sched_countdown_get(bool *active, uint32_t *remaining)
{
    taskENTER_CRITICAL(&s_cd_mux);
    bool a = s_cd_active;
    int64_t left = s_cd_deadline_us - esp_timer_get_time();
    uint32_t r = a && left > 0 ? (uint32_t)((left + 999999) / 1000000) : 0;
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

static void consider(shutdown_t *next, stop_source_t source, uint32_t seconds)
{
    if (next->source == STOP_NONE || next->source == STOP_SYNC || seconds < next->seconds)
        *next = (shutdown_t){source, seconds};
}

shutdown_t sched_next_shutdown(void)
{
    taskENTER_CRITICAL(&s_cd_mux);
    shutdown_t next = s_schedule;
    if (s_cd_active) {
        int64_t us = s_cd_deadline_us - esp_timer_get_time();
        consider(&next, STOP_COUNTDOWN, us > 0 ? (uint32_t)((us + 999999) / 1000000) : 0);
    }
    taskEXIT_CRITICAL(&s_cd_mux);
    uint32_t limit = psu_limit_seconds();
    if (limit) consider(&next, STOP_LIMIT, limit);
    return next;
}

// Called after firing this minute's tasks. Beijing time has no daylight-saving transitions.
static void consider_timer(shutdown_t *next, const period_task_t *tk, const struct tm *now, bool valid)
{
    bool period = tk->type == PTASK_PERIOD;
    if (!tk->enabled || (!period && (tk->type != PTASK_OFF || tk->fired))) return;
    int start = tk->start_hour * 60 + tk->start_minute;
    int end = period ? tk->end_hour * 60 + tk->end_minute : start;
    if (period && start == end) return;
    if (!valid) {
        if (next->source == STOP_NONE) next->source = STOP_SYNC;
        return;
    }
    int current = (now->tm_hour * 60 + now->tm_min) * 60 + now->tm_sec;
    int length = (end - start + 1440) % 1440 * 60;
    for (int offset = 0; offset <= 7; ++offset) {
        int left = offset * 86400 + end * 60 - current;
        if (left <= 0) continue;
        // A one-shot period may only stop after its own start has fired.
        if (period && tk->repeat == PREPEAT_ONCE && !tk->fired && left <= length) continue;
        struct tm day = *now;
        day.tm_wday = (now->tm_wday + offset + (start > end ? 6 : 0)) % 7;
        if (!repeat_matches(tk->repeat, tk->weekdays, &day)) continue;
        consider(next, STOP_TIMER, (uint32_t)left);
        break;
    }
}

/* returns true if the task should be disabled after this firing */
static bool fire_period_task(period_task_t *tk)
{
    events_add((event_t){.kind = tk->type == PTASK_ON ? EV_TIMER_ON : EV_TIMER_OFF, .id = tk->id});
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

static float condition_value(const cond_task_t *ct, const pmbus_data_t *pm, float chip_temp)
{
    if (ct->domain == CDOM_INPUT || ct->domain == CDOM_OUTPUT) {
        bool out = ct->domain == CDOM_OUTPUT;
        switch (ct->quantity) {
        case CQUANT_CURRENT: return pm->val[out ? IOUT : IIN];
        case CQUANT_POWER: return pm->val[out ? POUT : PIN_W];
        case CQUANT_VOLTAGE: return out && pm->vout_estimated ? NAN : pm->val[out ? VOUT : VIN];
        case CQUANT_WH:
        case CQUANT_KWH:
            if (!isfinite(pm->val[out ? POUT : PIN_W])) return NAN;
            return (out ? pm->energy_wh : pm->input_wh) / (ct->quantity == CQUANT_KWH ? 1000 : 1);
        case CQUANT_AH: return out && isfinite(pm->val[IOUT]) ? pm->energy_ah : NAN;
        case CQUANT_LOAD: return out ? pm->load : NAN;
        case CQUANT_EFFICIENCY: return out ? pm->efficiency : NAN;
        case CQUANT_RPM: return out ? pm->val[FAN1] : NAN;
        default: return NAN;
        }
    }
    if (ct->domain != CDOM_THERMAL) return NAN;
    if (ct->quantity == CTHERM_CHIP) return chip_temp;
    if (ct->quantity >= CTHERM_T1 && ct->quantity <= CTHERM_T3)
        return pm->val[TEMP1 + ct->quantity - CTHERM_T1];
    if (ct->quantity != CTHERM_MEAN) return NAN;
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
    // A short off/on sequence may fit between two 1 Hz automation ticks.
    static bool was_on;
    if (!psu_on && was_on && settings_lock()) {
        fan_tick(now_ms, NULL, false, -1);
        memset(s_cond_since_ms, 0, sizeof s_cond_since_ms);
        memset(s_cond_fired, 0, sizeof s_cond_fired);
        settings_unlock();
        taskENTER_CRITICAL(&s_cd_mux);
        if (s_schedule.source == STOP_CONDITION) s_schedule = (shutdown_t){0};
        taskEXIT_CRITICAL(&s_cd_mux);
        was_on = false;
    }
    if (psu_on) was_on = true;
    // The deadline starts at the web request, not the scheduler's previous whole second.
    bool fire_cd = false;
    taskENTER_CRITICAL(&s_cd_mux);
    if (s_cd_active && esp_timer_get_time() >= s_cd_deadline_us) {
        s_cd_active = false;
        fire_cd = true;
    }
    taskEXIT_CRITICAL(&s_cd_mux);
    if (fire_cd) {
        events_add((event_t){.kind = EV_COUNTDOWN});
        ESP_LOGI(TAG, "countdown reached 0 -> power OFF");
        psu_ctrl_post_off();
    }

    uint32_t elapsed = (now_ms - s_last_ms) / 1000u;
    if (!elapsed) return;
    s_last_ms += elapsed * 1000u;
    /* ---------- time based tasks ---------- */
    time_t t = time(NULL);
    struct tm tm_now;
    localtime_r(&t, &tm_now);
    bool time_valid = wifi_mgr_clock_ready() && (tm_now.tm_year + 1900) >= 2024;
    uint32_t min_key = (uint32_t)(t / 60);
    const float chip_temp = psu_on ? system_info_get().chip_temp : NAN;

    if (!settings_lock()) return;
    if (atomic_exchange(&s_tasks_changed, false)) {
        memset(s_cond_since_ms, 0, sizeof(s_cond_since_ms));
        memset(s_cond_fired, 0, sizeof(s_cond_fired));
    }
    shutdown_t next = {0};
    /* ---------- condition tasks ---------- */
    int rule = -1;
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
            float v = condition_value(ct, pm, chip_temp);
            bool met = isfinite(v) && (ct->compare == CCMP_GE ? v >= ct->threshold :
                ct->compare == CCMP_LE ? v <= ct->threshold : ct->compare == CCMP_GT && v > ct->threshold);
            if (!met) {
                s_cond_since_ms[i] = 0;
                s_cond_fired[i] = false;
                continue;
            }
            if (s_cond_fired[i] && ct->action == CACTION_SHUTDOWN) continue;
            if (s_cond_since_ms[i] == 0) {
                s_cond_since_ms[i] = now_ms;
                ESP_LOGI(TAG, "condition task #%lu satisfied (%.2f, sustained timer started)",
                         (unsigned long)ct->id, v);
            }
            uint32_t held = now_ms - s_cond_since_ms[i], required = duration_seconds(ct) * 1000u;
            if (held < required && ct->action == CACTION_SHUTDOWN)
                consider(&next, STOP_CONDITION, (required - held + 999u) / 1000u);
            if (held >= required) {
                if (!s_cond_fired[i]) {
                    unsigned metric = ct->domain == CDOM_THERMAL && ct->quantity == CTHERM_CHIP
                                          ? EVENT_CHIP_TEMP : 2 * ct->domain + ct->quantity;
                    if (ct->domain != CDOM_THERMAL && ct->quantity >= CQUANT_VOLTAGE)
                        metric = (ct->domain == CDOM_INPUT ? EVENT_INPUT_V : EVENT_OUTPUT_V) +
                                 ct->quantity - CQUANT_VOLTAGE;
                    events_add((event_t){.kind = ct->action == CACTION_FAN ? EV_FAN : EV_CONDITION,
                        .id = ct->id, .threshold = ct->threshold, .measured = v, .duration = ct->duration,
                        .unit = ct->duration_unit, .fan = ct->fan_percent,
                        .metric = metric | (ct->compare == CCMP_LE ? EVENT_LE : ct->compare == CCMP_GT ? EVENT_GT : 0)});
                    s_cond_fired[i] = true;
                }
                if (ct->action == CACTION_FAN) {
                    if (ct->fan_percent > rule) rule = ct->fan_percent;
                    continue;
                }
                ESP_LOGI(TAG, "condition task #%lu held for %u s -> power OFF", (unsigned long)ct->id,
                         (unsigned)duration_seconds(ct));
                psu_ctrl_post_off();
            }
        }
    } else {
        memset(s_cond_since_ms, 0, sizeof(s_cond_since_ms));
        memset(s_cond_fired, 0, sizeof(s_cond_fired));
    }

    bool failed = fan.failed;
    fan_tick(now_ms, pm, psu_on, rule);
    if (!failed && fan.failed) events_failure((event_t){.kind = EV_FAN_FAILED}, pm, now_ms);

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
                    events_add((event_t){.kind = EV_TIMER_ON, .id = tk->id});
                    psu_ctrl_post_on();
                } else if (end_match) {
                    if (tk->repeat == PREPEAT_ONCE && !tk->fired) continue;
                    s_period_last_min[i] = min_key;
                    ESP_LOGI(TAG, "task #%lu: PERIOD end -> power OFF", (unsigned long)tk->id);
                    events_add((event_t){.kind = EV_TIMER_OFF, .id = tk->id});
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
    app_settings_t *settings = settings_get();
    for (int i = 0; i < settings->period_count; ++i)
        consider_timer(&next, &settings->period_tasks[i], &tm_now, time_valid);
    taskENTER_CRITICAL(&s_cd_mux);
    s_schedule = next;
    taskEXIT_CRITICAL(&s_cd_mux);
    settings_unlock();
}
