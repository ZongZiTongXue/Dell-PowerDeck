#include "psu_ctrl.h"
#include "events.h"

#include <stddef.h>
#include <stdatomic.h>

#include "board.h"
#include "telemetry.h"
#include "pmbus.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "psu";

static _Atomic psu_state_t s_state = PSU_STATE_OFF;
static _Atomic psu_fault_t s_fault = PSU_FAULT_NONE;
static uint32_t s_state_ms; /* time of entering the current state */

static atomic_bool limit_reached;
static atomic_uint remaining_seconds;
static int64_t on_since;
static atomic_uint session_seconds = UINT32_MAX;

static atomic_int recovery = -1;
static uint32_t clear_at;
static _Atomic(const char *) recovery_wait = "";
static bool clearing_trip, input_ack_sent;
static unsigned input_checks;
static uint32_t input_checked_ms;
static uint32_t input_ack_at;
static bool booting, retry_used, resume_standby;
static uint32_t retry_started_ms;
#define RESTART_GUARD_MS 30000u
static uint8_t memory;

static bool remember(uint8_t state)
{
    if (memory == state) return true;
    if (power_memory_save(state)) {
        memory = state;
        return true;
    }
    recovery = -1;
    s_fault = PSU_FAULT_STORAGE;
    s_state = PSU_STATE_FAULT;
    return false;
}

uint32_t psu_output_seconds(void) { return session_seconds; }

void psu_finish_startup(void)
{
    booting = false;
    // The short Loading self-test is not a user output session.
    if (s_state != PSU_STATE_ON) session_seconds = UINT32_MAX;
}

static void update_session(void)
{
    if (s_state == PSU_STATE_ON) {
        uint32_t seconds = (uint32_t)((esp_timer_get_time() - on_since) / 1000000);
        if (seconds != session_seconds) session_seconds = seconds;
    }
}
static atomic_bool s_alert;     /* sticky PS_INT_L alert                */
static atomic_bool s_int_event; /* set by falling-edge ISR / tick       */
static bool s_int_prev_low;

enum { REQ_ON = 1, REQ_OFF = 2, REQ_CLEAR = 4 };
static atomic_uint s_requests;
static portMUX_TYPE s_gate = portMUX_INITIALIZER_UNLOCKED;
static bool s_starting, s_standby_io;
static maintenance_t s_maintenance;

// Reserve only the duration of one PMBus transaction. Never hold a critical section across I2C.
bool psu_standby_io_begin(void)
{
    taskENTER_CRITICAL(&s_gate);
    bool ok = s_state == PSU_STATE_OFF && !s_starting && !s_maintenance && !s_standby_io;
    if (ok) s_standby_io = true;
    taskEXIT_CRITICAL(&s_gate);
    return ok;
}
void psu_standby_io_end(void)
{
    taskENTER_CRITICAL(&s_gate);
    s_standby_io = false;
    taskEXIT_CRITICAL(&s_gate);
}

// Claim an idle board before an update, excluding a concurrent GPIO start sequence.
bool psu_maintenance_begin(maintenance_t action)
{
    if (action != MAINT_REBOOT && action != MAINT_OTA) return false;
    taskENTER_CRITICAL(&s_gate);
    bool idle = s_state == PSU_STATE_OFF && !s_starting && !s_maintenance && !s_standby_io;
    if (idle) s_maintenance = action;
    taskEXIT_CRITICAL(&s_gate);
    return idle;
}
void psu_maintenance_end(void)
{
    taskENTER_CRITICAL(&s_gate);
    s_maintenance = MAINT_NONE;
    taskEXIT_CRITICAL(&s_gate);
}
maintenance_t psu_maintenance(void)
{
    taskENTER_CRITICAL(&s_gate);
    maintenance_t active = s_maintenance;
    taskEXIT_CRITICAL(&s_gate);
    return active;
}

/* ---- AC_OK / PWR_OK glitch filter ----
 * PWR_OK may bounce while the PSU is ramping; one wrong sample used to put
 * the state machine into FAULT and release PS_ON / PS_KILL straight away.
 * Both inputs now have to hold a new level for SENSE_FILTER_MS before it
 * counts. */
#define SENSE_FILTER_MS 100u
static bool s_ac_raw_prev, s_ac_stable;
static uint32_t s_ac_changed_ms;
static bool s_pg_raw_prev, s_pg_stable;
static uint32_t s_pg_changed_ms;

static bool qual_sense(bool raw, bool *raw_prev, bool *stable, uint32_t *changed_ms, uint32_t now)
{
    if (raw != *raw_prev) {
        *raw_prev = raw;
        *changed_ms = now;
    }
    if ((now - *changed_ms) >= SENSE_FILTER_MS) {
        *stable = raw;
    }
    return *stable;
}

static inline uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void IRAM_ATTR ps_int_isr(void *arg)
{
    (void)arg;
    s_int_event = true;
}

bool psu_ctrl_ac_ok(void)
{
    return gpio_get_level(PIN_AC_OK) != 0;
}
bool psu_ac_qualified(void)
{
    return s_ac_stable && psu_ctrl_ac_ok() && now_ms() - s_ac_changed_ms >= SENSE_FILTER_MS;
}
bool psu_ctrl_pwr_ok(void)
{
    return gpio_get_level(PIN_PWR_OK) != 0;
}
bool psu_ctrl_ps_int_low(void)
{
    return gpio_get_level(PIN_PS_INT_L) == 0;
}

psu_state_t psu_ctrl_state(void)
{
    return s_state;
}
psu_fault_t psu_ctrl_fault(void)
{
    return s_fault;
}

const char *psu_ctrl_state_str(psu_state_t st)
{
    switch (st) {
    case PSU_STATE_OFF:
        return "OFF";
    case PSU_STATE_STARTING:
        return "STARTING";
    case PSU_STATE_ON:
        return "ON";
    case PSU_STATE_FAULT:
        return "FAULT";
    default:
        return "?";
    }
}

const char *psu_ctrl_fault_str(psu_fault_t f)
{
    switch (f) {
    case PSU_FAULT_NONE:
        return "none";
    case PSU_FAULT_START_TIMEOUT:
        return "PWR_OK timeout";
    case PSU_FAULT_PWR_OK_LOST:
        return "PWR_OK lost";
    case PSU_FAULT_AC_LOST:
        return "AC lost";
    case PSU_FAULT_OUTPUT_LOST:
        return "output lost (PMBus OFF)";
    case PSU_FAULT_OVERCURRENT: return "output overcurrent";
    case PSU_FAULT_OC_LOW: return "overcurrent with low output voltage";
    case PSU_FAULT_INTERLOCK: return "automatic start inhibited";
    case PSU_FAULT_STORAGE: return "storage failure";
    default:
        return "other";
    }
}

/* ---- drive sequencing -------------------------------------------------
 * GPIO HIGH turns the DTC143ZCA on, which pulls the PSU pin LOW.
 * Start: release KILL first, then ON.  Stop: release ON first, then KILL.
 */
static void outputs_start(void)
{
    gpio_set_level(PIN_PS_KILL, 1);
    vTaskDelay(pdMS_TO_TICKS(PSU_START_STEP_MS));
    gpio_set_level(PIN_PS_ON, 1);
}

static void outputs_stop(void)
{
    update_session();
    gpio_set_level(PIN_PS_ON, 0);
    vTaskDelay(pdMS_TO_TICKS(PSU_STOP_STEP_MS));
    gpio_set_level(PIN_PS_KILL, 0);
}

static void fault_enter(psu_fault_t f)
{
    bool interrupted = f == PSU_FAULT_AC_LOST && !booting && s_state == PSU_STATE_ON;
    bool idle_loss = f == PSU_FAULT_AC_LOST && s_state == PSU_STATE_OFF;
    outputs_stop();
    bool enabled = f == PSU_FAULT_AC_LOST && deck_get().ac_recover;
    recovery_wait = interrupted && enabled ? "等待交流恢复" : "";
    input_checks = input_checked_ms = 0;
    input_ack_sent = false;
    resume_standby = idle_loss && memory == MEMORY_OFF && enabled;
    recovery = interrupted && enabled ? 0 : -1;
    s_state = PSU_STATE_FAULT;
    s_fault = f;
    if (!interrupted && !idle_loss)
        remember(f == PSU_FAULT_OC_LOW ? MEMORY_OC_LV : f == PSU_FAULT_OVERCURRENT ? MEMORY_OC : MEMORY_LOCK);
    s_state_ms = now_ms();
    ESP_LOGE(TAG, "FAULT latched: %s (%s) -- outputs released", psu_ctrl_fault_str(f),
             psu_ctrl_state_str(s_state));
}

void psu_ctrl_init(void)
{
    /* force both transistor bases low BEFORE enabling the outputs */
    gpio_set_level(PIN_PS_ON, 0);
    gpio_set_level(PIN_PS_KILL, 0);
    gpio_set_level(PIN_STATUS_LED, BOARD_LED_ACTIVE_LEVEL ? 0 : 1);

    gpio_config_t out_cfg = {
        .pin_bit_mask = (1ULL << PIN_PS_ON) | (1ULL << PIN_PS_KILL) | (1ULL << PIN_STATUS_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&out_cfg));

    /* AC_OK, PWR_OK, PS_INT_L: weak internal pull-ups are enabled only as a
     * fallback; the board provides the real 3.3V pull-up / divider. */
    gpio_config_t in_cfg = {
        .pin_bit_mask = (1ULL << PIN_AC_OK) | (1ULL << PIN_PWR_OK),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&in_cfg));

    gpio_config_t int_cfg = {
        .pin_bit_mask = (1ULL << PIN_PS_INT_L),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&int_cfg));

    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "gpio_install_isr_service: %s", esp_err_to_name(err));
    }
    err = gpio_isr_handler_add(PIN_PS_INT_L, ps_int_isr, NULL);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "PS_INT ISR not installed: %s (level polling still works)", esp_err_to_name(err));
    }

    s_state = PSU_STATE_OFF;
    s_fault = PSU_FAULT_NONE;
    booting = retry_used = clearing_trip = resume_standby = false;
    recovery = -1;
    s_alert = false;
    s_int_event = false;
    s_int_prev_low = false;
    s_state_ms = now_ms();

    /* start the glitch filters at the current pin levels */
    uint32_t now = now_ms();
    s_ac_raw_prev = s_ac_stable = psu_ctrl_ac_ok();
    s_pg_raw_prev = s_pg_stable = psu_ctrl_pwr_ok();
    s_ac_changed_ms = now;
    s_pg_changed_ms = now;

    ESP_LOGI(TAG, "init: PS_ON=IO%d PS_KILL=IO%d AC_OK=IO%d PWR_OK=IO%d PS_INT_L=IO%d", (int)PIN_PS_ON,
             (int)PIN_PS_KILL, (int)PIN_AC_OK, (int)PIN_PWR_OK, (int)PIN_PS_INT_L);
    ESP_LOGI(TAG, "boot inputs: AC_OK=%d PWR_OK=%d PS_INT_L=%d", (int)psu_ctrl_ac_ok(),
             (int)psu_ctrl_pwr_ok(), (int)psu_ctrl_ps_int_low());
}

bool psu_ctrl_request_on(void)
{
    if (s_state != PSU_STATE_OFF || clearing_trip) {
        return false;
    }
    if (!psu_ctrl_ac_ok()) {
        ESP_LOGW(TAG, "start refused: AC_OK is low");
        return false;
    }

    taskENTER_CRITICAL(&s_gate);
    bool allowed = !s_maintenance && !s_standby_io;
    if (allowed) s_starting = true;
    taskEXIT_CRITICAL(&s_gate);
    if (!allowed) return false;
    // An interrupted start must not be interpreted as a successful output after a reset.
    if (!remember(MEMORY_LOCK) || !psu_ctrl_ac_ok() || (atomic_load(&s_requests) & (REQ_OFF | REQ_CLEAR))) {
        taskENTER_CRITICAL(&s_gate);
        s_starting = false;
        taskEXIT_CRITICAL(&s_gate);
        return false;
    }
    ESP_LOGI(TAG, "start: PS_KILL=HIGH -> %d ms -> PS_ON=HIGH", PSU_START_STEP_MS);
    outputs_start();
    s_state = PSU_STATE_STARTING;
    taskENTER_CRITICAL(&s_gate);
    s_starting = false;
    taskEXIT_CRITICAL(&s_gate);
    s_fault = PSU_FAULT_NONE;
    s_state_ms = now_ms();
    ESP_LOGI(TAG, "waiting for PWR_OK (timeout %d ms)", PSU_PWR_OK_TIMEOUT_MS);
    return true;
}

void psu_ctrl_request_off(void)
{
    if (recovery >= 0) events_add((event_t){.kind = EV_CANCELLED});
    recovery_wait = "";
    recovery = -1;
    if (s_state == PSU_STATE_FAULT) {
        if (s_fault == PSU_FAULT_AC_LOST && memory == MEMORY_ON) remember(MEMORY_OFF);
        return;
    }
    if (s_state == PSU_STATE_OFF) return;
    ESP_LOGI(TAG, "stop: PS_ON=LOW -> %d ms -> PS_KILL=LOW", PSU_STOP_STEP_MS);
    outputs_stop();
    retry_used = false;
    if (!remember(MEMORY_OFF)) return;
    s_state = PSU_STATE_OFF;
    s_fault = PSU_FAULT_NONE;
    s_state_ms = now_ms();
}

static void release_latch(void)
{
    clearing_trip = false;
    if (s_state == PSU_STATE_FAULT) {
        recovery = -1;
        if (!remember(MEMORY_OFF)) return;
        retry_used = false;
        s_state = PSU_STATE_OFF;
        s_fault = PSU_FAULT_NONE;
        s_state_ms = now_ms();
        ESP_LOGI(TAG, "fault latch cleared -> OFF");
    }
    s_alert = false;
    s_int_event = false;
    s_int_prev_low = psu_ctrl_ps_int_low();
}

void psu_ctrl_clear_fault(void)
{
    if (s_fault == PSU_FAULT_OVERCURRENT || s_fault == PSU_FAULT_OC_LOW) {
        // CLEAR_FAULTS is asynchronous. Never re-arm using the old cached measurement.
        clearing_trip = true;
        clear_at = now_ms();
        return;
    }
    release_latch();
}

void psu_ctrl_post_on(void)
{
    if (!psu_maintenance()) atomic_fetch_or(&s_requests, REQ_ON);
}
void psu_ctrl_post_off(void)
{
    atomic_fetch_or(&s_requests, REQ_OFF);
}
void psu_ctrl_post_clear_faults(void)
{
    atomic_fetch_or(&s_requests, REQ_CLEAR);
}

void psu_ctrl_report_output_lost(void)
{
    if (s_state == PSU_STATE_ON) {
        ESP_LOGE(TAG, "PMBus cross-check: PSU reports OFF / VOUT~0 while PWR_OK reads high");
        fault_enter(PSU_FAULT_OUTPUT_LOST);
    }
}

void psu_ctrl_tick(void)
{
    uint32_t now = now_ms();

    /* deferred requests from other tasks (web / scheduler) */
    unsigned requests = atomic_exchange(&s_requests, 0);
    if (requests & REQ_OFF) psu_ctrl_request_off();
    if (requests & REQ_CLEAR) psu_ctrl_clear_fault();
    if (requests == REQ_ON) psu_ctrl_request_on(); // stop/clear always wins

    /* request_on/off block ~10 ms inside outputs_start/stop, so s_state_ms may
     * be newer than a timestamp captured before them.  Refresh it, otherwise
     * the unsigned (now - s_state_ms) underflows and STARTING is instantly
     * judged as a timeout. */
    now = now_ms();

    /* log raw sense edges so noise / loose wires / touch glitches are visible */
    bool ac_raw = psu_ctrl_ac_ok();
    if (ac_raw != s_ac_raw_prev) {
        ESP_LOGW(TAG, "AC_OK raw %d -> %d", (int)s_ac_raw_prev, (int)ac_raw);
    }
    bool pg_raw = psu_ctrl_pwr_ok();
    if (pg_raw != s_pg_raw_prev) {
        ESP_LOGW(TAG, "PWR_OK raw %d -> %d", (int)s_pg_raw_prev, (int)pg_raw);
    }
    bool ac = qual_sense(ac_raw, &s_ac_raw_prev, &s_ac_stable, &s_ac_changed_ms, now);
    bool pg = qual_sense(pg_raw, &s_pg_raw_prev, &s_pg_stable, &s_pg_changed_ms, now);
    bool int_low = psu_ctrl_ps_int_low();

    if (s_state == PSU_STATE_STARTING) {
        if (!ac) {
            fault_enter(PSU_FAULT_AC_LOST);
        } else if (pg) {
            uint32_t took = now - s_state_ms;
            on_since = esp_timer_get_time();
            session_seconds = 0;
            if (!booting && !remember(MEMORY_ON)) {
                outputs_stop();
                return;
            }
            s_state = PSU_STATE_ON;
            if (retry_used) events_add((event_t){.kind = EV_RECOVERED});
            limit_reached = false;
            s_state_ms = now;
            ESP_LOGI(TAG, "PWR_OK high -> PSU ON (%lu ms after request)", (unsigned long)took);
        } else if ((int32_t)(now - s_state_ms) >= PSU_PWR_OK_TIMEOUT_MS) {
            fault_enter(PSU_FAULT_START_TIMEOUT);
        }
    } else if (s_state == PSU_STATE_ON) {
        update_session();
        if (!ac) {
            fault_enter(PSU_FAULT_AC_LOST);
        } else if (!pg) {
            fault_enter(PSU_FAULT_PWR_OK_LOST);
        }
    } else if (s_state == PSU_STATE_OFF) {
        /* AC loss must also be reported while sitting in standby (no output):
         * previously AC_OK was only looked at in STARTING / ON. */
        if (!ac && !booting) {
            ESP_LOGW(TAG, "AC lost while OFF -> AC_LOST fault");
            fault_enter(PSU_FAULT_AC_LOST);
        }
    }

    if (s_int_event || (int_low && !s_int_prev_low)) {
        s_alert = true;
        s_int_event = true;
        ESP_LOGW(TAG, "PS_INT_L asserted (falling edge) -> alert latched");
    }
    s_int_prev_low = int_low;
}

// Only called by the controller task. A cold start is distinct from a software/OTA reset.
bool psu_boot_plan(bool cold, unsigned mode)
{
    booting = true;
    memory = power_memory_read();
    if (memory >= MEMORY_LOCK) {
        fault_enter(memory == MEMORY_OC_LV ? PSU_FAULT_OC_LOW :
                    memory == MEMORY_OC ? PSU_FAULT_OVERCURRENT : PSU_FAULT_INTERLOCK);
        return false;
    }
    bool restore = memory == MEMORY_ON;
    if (!remember(MEMORY_OFF)) return false;
    return cold && (mode == POWER_START || (mode == POWER_RESTORE && restore));
}

void psu_inhibit_start(void)
{
    if (s_state == PSU_STATE_OFF) fault_enter(PSU_FAULT_INTERLOCK);
}

// Return a displayable reason for every interlock. The final start check is never bypassed.
static const char *start_blocker(const pmbus_data_t *d)
{
    if (!psu_ctrl_ac_ok() || !s_ac_stable) return "等待交流恢复";
    if (!psu_ac_qualified()) return "确认交流稳定";
    if (s_pg_stable || psu_ctrl_pwr_ok()) return "等待PWR_OK释放";
    if (psu_maintenance() || (atomic_load(&s_requests) & (REQ_CLEAR | REQ_OFF))) return "操作中";
    if (!d->online || !d->status_valid || now_ms() - d->sampled_ms > 1500 || d->status_word == 0xffff)
        return "等待PMBus数据";
    if (d->status_word & 0x2008) {
        int in = d->status[ST_INPUT];
        if (in <= 0 || in == 255) return "核对输入状态字";
        if (in & 0xc0) return "输入过压告警";
        if (in & 0x07) return "输入电流或功率异常";
        if (!(d->raw_mask & (1u << VIN))) return "等待输入电压";
        return "输入欠压告警";
    }
    // Standby OFF, PG# and unsupported-command CML are common on D495.
    if (d->status_word & ~0x0842u) return "电源状态异常";
    int cml = d->status[ST_CML];
    if ((d->status_word & 2) && cml > 0 && cml < 255 && (cml & 0x39)) return "总线通信告警";
    int iout = d->status[ST_IOUT];
    if (iout > 0 && iout < 255 && (iout & 0xc2)) return "输出电流告警";
    if (psu_ctrl_ps_int_low()) return "PS_INT告警";
    return NULL;
}

bool psu_auto_ready(const pmbus_data_t *d) { return !start_blocker(d); }
const char *psu_recovery_wait(void) { return s_fault == PSU_FAULT_AC_LOST ? recovery_wait : ""; }

static void cancel_recovery(void)
{
    if (recovery >= 0) {
        recovery_wait = "已取消自动恢复";
        recovery = -1;
        remember(MEMORY_OFF);
    }
}

int psu_recovery_seconds(void) { return recovery; }

void psu_supervise(const pmbus_data_t *d, bool cancel)
{
    uint32_t now = now_ms();
    psu_fault_t trip = output_trip(d);
    if (clearing_trip) {
        if (now - clear_at > 3000) clearing_trip = false;
        else if ((int32_t)(d->sampled_ms - clear_at) > 0 && d->online && d->status_valid &&
                 !trip && psu_auto_ready(d)) {
            release_latch();
            return;
        }
    }
    if (trip && (s_state != PSU_STATE_FAULT || s_fault == PSU_FAULT_AC_LOST ||
                 s_fault == PSU_FAULT_PWR_OK_LOST || s_fault == PSU_FAULT_OUTPUT_LOST ||
                 s_fault == PSU_FAULT_START_TIMEOUT || (s_fault == PSU_FAULT_OVERCURRENT && trip == PSU_FAULT_OC_LOW))) {
        fault_enter(trip);
        return;
    }
    if (retry_used && now - retry_started_ms >= RESTART_GUARD_MS) retry_used = false;
    // A standby interruption can only return to OFF. Never convert this to a start request.
    if (resume_standby) {
        if (s_fault != PSU_FAULT_AC_LOST || !deck_get().ac_recover || cancel) resume_standby = false;
        else if ((int32_t)(d->started_ms - s_ac_changed_ms) > 0 && !start_blocker(d)) {
            resume_standby = false;
            release_latch();
        }
    }
    // A concurrent non-input fault must invalidate the saved ON state even if AC retry is disabled.
    if (s_fault == PSU_FAULT_AC_LOST && memory == MEMORY_ON && d->online && d->status_valid &&
        d->status_word != 0xffff && (d->status_word & 0xd735u)) {
        fault_enter(PSU_FAULT_INTERLOCK);
        return;
    }
    if (recovery < 0) return;
    deck_settings_t cfg = deck_get();
    if (cancel || !cfg.ac_recover || s_state != PSU_STATE_FAULT || s_fault != PSU_FAULT_AC_LOST ||
        psu_maintenance() || (atomic_load(&s_requests) & (REQ_OFF | REQ_CLEAR))) {
        events_add((event_t){.kind = EV_CANCELLED});
        cancel_recovery();
        return;
    }
    if (!s_ac_stable && !psu_ctrl_ac_ok()) {
        // A further qualified loss before restart invalidates the previous input recheck.
        input_ack_sent = false;
        input_checks = 0;
    }
    if (!psu_ctrl_ac_ok() || !s_ac_stable || now - s_ac_changed_ms < SENSE_FILTER_MS) {
        recovery_wait = psu_ctrl_ac_ok() ? "确认交流稳定" : "等待交流恢复";
        recovery = 0;
        return;
    }
    // Time the qualified AC edge, not the web refresh or PMBus cadence. Require a fresh
    // post-return status before energizing, including when no extra delay is configured.
    uint32_t elapsed = now - s_ac_changed_ms - SENSE_FILTER_MS;
    if (elapsed >= 90000) {
        cancel_recovery();
        recovery_wait = "复核超时 已锁定";
        events_failure((event_t){.kind = EV_TIMEOUT}, d, now);
        return;
    }
    const char *block = (int32_t)(d->started_ms - s_ac_changed_ms) <= 0
                            ? "等待PMBus数据" : start_blocker(d);
    // Give the PSU time to release transient input flags on its own. Re-read under
    // the bus lock and allow at most one acknowledgement per interrupted session.
    if (!input_ack_sent && elapsed >= 1000 && !s_pg_stable && !psu_ctrl_pwr_ok() &&
        (!input_checks || (int32_t)(d->started_ms - input_checked_ms) >= 1000) &&
        (int32_t)(d->started_ms - s_ac_changed_ms) > 0 && now - d->sampled_ms <= 1500 &&
        d->online && d->status_valid && d->status_word != 0xffff && (d->status_word & 0x2008)) {
        input_checks++;
        input_checked_ms = d->started_ms;
        input_ack_sent = pmbus_ack_input_loss(d);
        input_ack_at = now_ms();
    }
    if (input_ack_sent) {
        if ((int32_t)(d->started_ms - input_ack_at) <= 0) block = "复核输入状态";
        else if (!block && (d->status[ST_INPUT] != 0 || d->status[ST_IOUT] != 0 ||
                            d->status[ST_VOUT] != 0 || d->status[ST_TEMP] != 0 ||
                            !(d->raw_mask & (1U << VIN)) || linear11(d->raw[VIN]) < 100 ||
                            linear11(d->raw[VIN]) > 240)) block = "输入状态未确认";
    }
    recovery_wait = block ? block : "";
    uint32_t delay = (uint32_t)cfg.ac_delay * 1000;
    uint32_t remaining = elapsed < delay ? delay - elapsed : 0;
    if (retry_used && RESTART_GUARD_MS - (now - retry_started_ms) > remaining) {
        remaining = RESTART_GUARD_MS - (now - retry_started_ms);
        if (!block) recovery_wait = "启动保护间隔";
    }
    if (remaining || block) {
        recovery = (int)((remaining + 999) / 1000);
        return;
    }
    recovery = -1;
    // Do not persist ON until PWR_OK confirms the new session.
    if (!remember(MEMORY_LOCK)) return;
    if (!psu_auto_ready(d)) {
        fault_enter(PSU_FAULT_INTERLOCK);
        return;
    }
    retry_used = true;
    retry_started_ms = now;
    s_state = PSU_STATE_OFF;
    s_fault = PSU_FAULT_NONE;
    s_alert = false;
    if (!psu_ctrl_request_on() && s_state != PSU_STATE_FAULT) fault_enter(PSU_FAULT_INTERLOCK);
}

bool psu_ctrl_alert(void)
{
    return s_alert;
}
void psu_ctrl_clear_alert(void)
{
    s_alert = false;
}

bool psu_ctrl_take_int_event(void)
{
    bool v = atomic_exchange(&s_int_event, false);
    if (v) s_alert = true;
    return v;
}

// Measured from debounced PWR_OK, independent of SNTP, display sleep and web sessions.
void psu_output_limit(uint16_t minutes)
{
    if (!minutes || s_state != PSU_STATE_ON) {
        remaining_seconds = 0;
        return;
    }
    int64_t remaining = (int64_t)minutes * 60000000 - (esp_timer_get_time() - on_since);
    if (remaining <= 0) {
        remaining_seconds = 0;
        limit_reached = true;
        events_add((event_t){.kind = EV_LIMIT, .duration = minutes});
        psu_ctrl_request_off();
        psu_ctrl_post_off(); // A simultaneous queued on request cannot defeat the limit.
    } else
        remaining_seconds = (unsigned)((remaining + 999999) / 1000000);
}
uint32_t psu_limit_seconds(void)
{
    return remaining_seconds;
}
bool psu_limit_reached(void)
{
    return limit_reached;
}
