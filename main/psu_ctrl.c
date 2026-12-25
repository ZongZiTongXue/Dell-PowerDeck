#include "psu_ctrl.h"

#include <stddef.h>
#include <stdatomic.h>

#include "board.h"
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

uint32_t psu_output_seconds(void) { return session_seconds; }

void psu_finish_startup(void)
{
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
static bool s_starting, s_maintenance;

// Claim an idle board before an update, excluding a concurrent GPIO start sequence.
bool psu_maintenance_begin(void)
{
    taskENTER_CRITICAL(&s_gate);
    bool idle = s_state == PSU_STATE_OFF && !s_starting && !s_maintenance;
    if (idle) s_maintenance = true;
    taskEXIT_CRITICAL(&s_gate);
    return idle;
}
void psu_maintenance_end(void)
{
    taskENTER_CRITICAL(&s_gate);
    s_maintenance = false;
    taskEXIT_CRITICAL(&s_gate);
}
bool psu_maintenance(void)
{
    taskENTER_CRITICAL(&s_gate);
    bool active = s_maintenance;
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
    outputs_stop();
    s_state = PSU_STATE_FAULT;
    s_fault = f;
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
    if (s_state != PSU_STATE_OFF) {
        return false;
    }
    if (!psu_ctrl_ac_ok()) {
        ESP_LOGW(TAG, "start refused: AC_OK is low");
        return false;
    }

    taskENTER_CRITICAL(&s_gate);
    bool allowed = !s_maintenance;
    if (allowed) s_starting = true;
    taskEXIT_CRITICAL(&s_gate);
    if (!allowed) return false;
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
    if (s_state == PSU_STATE_OFF || s_state == PSU_STATE_FAULT) {
        return;
    }
    ESP_LOGI(TAG, "stop: PS_ON=LOW -> %d ms -> PS_KILL=LOW", PSU_STOP_STEP_MS);
    outputs_stop();
    s_state = PSU_STATE_OFF;
    s_fault = PSU_FAULT_NONE;
    s_state_ms = now_ms();
}

void psu_ctrl_clear_fault(void)
{
    if (s_state == PSU_STATE_FAULT) {
        s_state = PSU_STATE_OFF;
        s_fault = PSU_FAULT_NONE;
        s_state_ms = now_ms();
        ESP_LOGI(TAG, "fault latch cleared -> OFF");
    }
    s_alert = false;
    s_int_event = false;
    s_int_prev_low = psu_ctrl_ps_int_low();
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
            s_state = PSU_STATE_ON;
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
        if (!ac) {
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
