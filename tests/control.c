// Pin-level simulator for the real psu_ctrl.c and scheduler, with a monotonic test clock.
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "portal.h"
#include <stddef.h>
#include <time.h>
#undef NDEBUG
#include <assert.h>
#include "psu_ctrl.h"
#include "settings.h"
#include "telemetry.h"
#define GPIO_NUM_0 0
#define GPIO_NUM_1 1
#define GPIO_NUM_5 5
#define GPIO_NUM_6 6
#define GPIO_NUM_7 7
#define GPIO_NUM_10 10
#define GPIO_MODE_INPUT 1
#define GPIO_MODE_OUTPUT 2
#define GPIO_PULLUP_DISABLE 0
#define GPIO_PULLUP_ENABLE 1
#define GPIO_PULLDOWN_DISABLE 0
#define GPIO_INTR_DISABLE 0
#define GPIO_INTR_NEGEDGE 1
#define IRAM_ATTR
#define ESP_LOGW(...)
#define ESP_LOGE(...)
#define ESP_LOGI(...)
#define ESP_OK 0
#define ESP_ERR_INVALID_STATE 1
#define ESP_ERROR_CHECK(x) ((void)(x))
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(p) (void)(p)
#define taskEXIT_CRITICAL(p) (void)(p)
#define pdMS_TO_TICKS(t) (t)
typedef int esp_err_t;
typedef void *i2c_master_bus_handle_t;
typedef struct {
    int pin_bit_mask, mode, pull_up_en, pull_down_en, intr_type;
} gpio_config_t;
static uint32_t ms, kill_changed, on_changed;
static int gpio[12];
static void (*irq)(void *);
static int64_t esp_timer_get_time(void)
{
    return (int64_t)ms * 1000;
}
static void vTaskDelay(int ticks)
{
    ms += ticks;
}
static int gpio_config(void *p)
{
    return 0;
}
static int gpio_install_isr_service(int flags)
{
    return 0;
}
static int gpio_isr_handler_add(int pin, void (*cb)(void *), void *arg)
{
    irq = cb;
    return 0;
}
static int gpio_get_level(int pin)
{
    return gpio[pin];
}
static void gpio_set_level(int pin, int level)
{
    if (pin == 1 && level) assert(gpio[10] && ms - kill_changed >= 10);
    if (pin == 10 && !level && gpio[10]) assert(!gpio[1] && ms - on_changed >= 10);
    if (pin == 1) on_changed = ms;
    if (pin == 10) kill_changed = ms;
    gpio[pin] = level;
}
static uint8_t record;
static bool fail_record;
static deck_settings_t policy = {.ac_delay = 5};
deck_settings_t deck_get(void) { return policy; }
uint8_t power_memory_read(void) { return record; }
bool power_memory_save(uint8_t state) {
    if (fail_record) return false;
    record = state;
    return true;
}
static int input_ack_count, unavailable = 4;
bool pmbus_ack_input_loss(const pmbus_data_t *sample) {
    if (unavailable > 0) { --unavailable; return false; }
    ++input_ack_count;
    return true;
}
#include "events.h"
static event_t last_event;
void events_add(event_t e) { last_event = e; }
void events_failure(event_t e, const pmbus_data_t *d, uint32_t now) { last_event = e; }
#include "psu_ctrl.c"
#include "startup.c"
static bool clock_ready;
bool wifi_mgr_clock_ready(void)
{
    return clock_ready;
}
static app_settings_t cfg;
app_settings_t *settings_get(void)
{
    return &cfg;
}
bool settings_save(void)
{
    return true;
}
bool settings_lock(void)
{
    return true;
}
void settings_unlock(void)
{
}
static cooling_t cool = {.fixed = 60, .temp = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100}, .speed = {35, 35, 35, 45, 60, 80, 100, 100, 100, 100}};
const cooling_t *cooling_get(void) { return &cool; }
static int writes, command;
static bool fail_fan;
esp_err_t pmbus_write_fan_percent(uint8_t percent)
{
    if (fail_fan) return ESP_ERR_INVALID_STATE;
    writes++;
    command = percent;
    return ESP_OK;
}
esp_err_t pmbus_write_standby_fan(uint8_t percent) { return pmbus_write_fan_percent(percent); }
static struct tm date;
#define time(p) ((time_t)ms + 1704067200)
#define localtime_r(t, out) (*(out) = date)
#define TAG SCHEDULE_TAG
#include "system_info.h"
static float mock_chip_temp = NAN;
system_info_t system_info_get(void) { return (system_info_t){.chip_temp = mock_chip_temp}; }
#include "sched.c"
#undef TAG
static void advance(int dt)
{
    ms += dt;
    psu_ctrl_tick();
}
static void off(void)
{
    assert(!gpio[1] && !gpio[10]);
}
int main(void)
{
    // DNS for the local Wi-Fi sign-in page. An IPv6 question gets an empty answer.
    uint8_t query[64] = {0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 4, 'd', 'e', 'c', 'k', 0, 0, 1, 0, 1};
    assert(portal_reply(query, 22, sizeof query) == 38 && query[7] == 1 && query[0] == 0x12 &&
           query[1] == 0x34);
    assert(query[34] == 192 && query[35] == 168 && query[36] == 4 && query[37] == 1);
    query[2] = 1;
    query[7] = 0;
    query[19] = 28;
    assert(portal_reply(query, 22, sizeof query) == 22 && query[7] == 0);
    query[2] = 1;
    assert(!portal_reply(query, 18, sizeof query));

    gpio[0] = gpio[5] = 1;
    psu_ctrl_init();
    off();
    startup_t b = {.start = ms};
    assert(startup_step(&b, ms, false, false) == BOOT_LOADING);
    advance(3500);
    assert(startup_step(&b, ms, false, false) == BOOT_DONE && !b.ap_requested);
    b = (startup_t){.start = ms};
    assert(startup_step(&b, ms, true, false) == BOOT_RESET);
    advance(150);
    assert(startup_step(&b, ms, false, false) == BOOT_LOADING && b.ap_requested && b.cancelled);
    advance(3500);
    assert(startup_step(&b, ms, false, false) == BOOT_DONE && b.ap_requested && !b.reset);
    off();
    b = (startup_t){.start = ms};
    assert(startup_step(&b, ms, false, true) == BOOT_WAIT);
    advance(400);
    gpio[7] = 1;
    advance(0);
    advance(99);
    assert(startup_step(&b, ms, false, true) == BOOT_WAIT);
    advance(1);
    assert(startup_step(&b, ms, false, true) == BOOT_HOLD);
    uint32_t confirmed = ms;
    advance(499);
    assert(startup_step(&b, ms, false, true) == BOOT_HOLD && gpio[1]);
    advance(1);
    assert(startup_step(&b, ms, false, true) == BOOT_PASS && on_changed - confirmed == 500);
    off();
    gpio[7] = 0;
    advance(0);
    advance(101);
    b = (startup_t){.start = ms};
    assert(startup_step(&b, ms, false, true) == BOOT_WAIT);
    advance(3501);
    assert(startup_step(&b, ms, false, true) == BOOT_DONE && psu_ctrl_fault() == PSU_FAULT_START_TIMEOUT);
    off();
    psu_ctrl_clear_fault();
    b = (startup_t){.start = ms};
    assert(startup_step(&b, ms, false, true) == BOOT_WAIT);
    advance(10);
    assert(startup_step(&b, ms, true, true) == BOOT_RESET);
    off();
    advance(5000);
    assert(startup_step(&b, ms, true, true) == BOOT_RELEASE);
    assert(startup_step(&b, ms, false, true) == BOOT_RELEASE);
    advance(200);
    assert(startup_step(&b, ms, false, true) == BOOT_SAVED);
    off();
    b = (startup_t){.start = ms};
    startup_step(&b, ms, true, true);
    advance(4999);
    assert(startup_step(&b, ms, false, true) == BOOT_DONE && b.cancelled && !b.ap_requested);
    off();
    psu_finish_startup();
    assert(psu_output_seconds() == UINT32_MAX);
    assert(!psu_maintenance_begin(MAINT_NONE));
    assert(psu_maintenance_begin(MAINT_REBOOT));
    assert(!psu_maintenance_begin(MAINT_OTA) && psu_maintenance() == MAINT_REBOOT);
    assert(!psu_ctrl_request_on());
    psu_maintenance_end();
    assert(psu_maintenance() == MAINT_NONE);
    assert(psu_maintenance_begin(MAINT_OTA) && psu_maintenance() == MAINT_OTA);
    assert(!psu_ctrl_request_on());
    psu_ctrl_post_on();
    advance(50);
    off();
    psu_maintenance_end();
    advance(20);
    off();
    psu_ctrl_post_off();
    psu_ctrl_post_on();
    advance(10);
    off();
    psu_ctrl_post_on();
    advance(10);
    assert(psu_ctrl_state() == PSU_STATE_STARTING);
    assert(!psu_maintenance_begin(MAINT_REBOOT) && !psu_maintenance_begin(MAINT_OTA));
    gpio[7] = 1;
    advance(0);
    advance(99);
    assert(psu_ctrl_state() == PSU_STATE_STARTING);
    advance(1);
    assert(psu_ctrl_state() == PSU_STATE_ON);
    gpio[7] = 0;
    advance(1);
    gpio[7] = 1;
    advance(60);
    advance(110);
    assert(psu_ctrl_state() == PSU_STATE_ON);
    assert(psu_output_seconds() == 0);
    advance(93784000);
    assert(psu_output_seconds() == 93784);
    irq(NULL);
    advance(1);
    assert(psu_ctrl_alert() && psu_ctrl_take_int_event());
    gpio[7] = 0;
    advance(0);
    advance(110);
    assert(psu_ctrl_fault() == PSU_FAULT_PWR_OK_LOST);
    assert(psu_output_seconds() == 93784);
    off();
    psu_ctrl_post_off();
    advance(1);
    assert(psu_ctrl_state() == PSU_STATE_FAULT);
    psu_ctrl_post_clear_faults();
    psu_ctrl_post_on();
    advance(1);
    assert(psu_ctrl_state() == PSU_STATE_OFF);
    off();
    assert(psu_ctrl_request_on());
    advance(3501);
    assert(psu_ctrl_fault() == PSU_FAULT_START_TIMEOUT);
    off();
    psu_ctrl_clear_fault();
    gpio[0] = 0;
    advance(1);
    advance(100);
    assert(psu_ctrl_fault() == PSU_FAULT_AC_LOST);
    off();
    gpio[0] = 1;
    advance(0);
    advance(100);
    psu_ctrl_clear_fault();
    assert(psu_ctrl_request_on());
    gpio[7] = 1;
    advance(0);
    advance(100);
    psu_ctrl_report_output_lost();
    off();
    assert(psu_ctrl_fault() == PSU_FAULT_OUTPUT_LOST);
    psu_ctrl_clear_fault();
    assert(psu_ctrl_request_on());
    advance(100);
    assert(psu_output_seconds() == 0);
    pmbus_data_t pm;
    telemetry_reset(&pm);
    pm.online = true;
    // Real scheduler with a recording fan command. No writes on a fresh automatic PSU.
    sched_tick(1000, &pm, true);
    assert(!writes);
    cool.mode = COOL_CURVE;
    pm.val[TEMP1] = 35;
    pm.val[TEMP2] = 55;
    sched_tick(2000, &pm, true);
    assert(writes == 1 && command == 70);
    sched_tick(3000, &pm, true);
    assert(writes == 1);
    cool.source = 1;
    sched_tick(4000, &pm, true);
    assert(command == 40);
    pm.val[TEMP1] = NAN;
    sched_tick(5000, &pm, true);
    assert(command == 0 && fan.no_sensor);
    pm.val[TEMP1] = 80;
    sched_tick(6000, &pm, true);
    assert(command == 100);
    pm.val[TEMP1] = 10;
    sched_tick(7000, &pm, true);
    assert(command == 35);
    cool.mode = COOL_FIXED;
    pm.val[POUT] = 250;
    cfg.cond_count = 2;
    cfg.cond_tasks[0] = (cond_task_t){.domain = CDOM_OUTPUT, .quantity = CQUANT_POWER, .enabled = true,
                                      .action = CACTION_FAN, .fan_percent = 80, .threshold = 150};
    cfg.cond_tasks[1] = cfg.cond_tasks[0];
    cfg.cond_tasks[1].threshold = 200;
    cfg.cond_tasks[1].fan_percent = 90;
    sched_tick(8000, &pm, true);
    assert(command == 90 && sched_fan_manual(30) != ESP_OK);
    pm.val[POUT] = 175;
    sched_tick(9000, &pm, true);
    assert(command == 80);
    cfg.cond_count = 0;
    sched_notify_tasks_changed();
    sched_tick(10000, &pm, true);
    assert(command == 60);
    assert(sched_fan_manual(72) == ESP_OK);
    sched_tick(11000, &pm, true);
    assert(command == 72);
    sched_tick(11100, &pm, false);
    assert(!fan.manual);
    fail_fan = true;
    sched_tick(13000, &pm, true);
    assert(fan.failed && fan.sent == -1);
    fail_fan = false;
    sched_tick(18000, &pm, true);
    assert(!fan.failed && command == 60);
    cool.mode = COOL_AUTO;
    sched_fan_resume();
    sched_tick(19000, &pm, true);
    assert(command == 0);
    cfg.cond_count = 1;
    cfg.cond_tasks[0].duration = 1;
    sched_tick(20000, &pm, true);
    sched_tick(79000, &pm, true);
    assert(command == 0);
    sched_tick(80000, &pm, true);
    assert(command == 80);
    pm.val[POUT] = NAN;
    sched_tick(81000, &pm, true);
    assert(command == 0);
    cfg.cond_tasks[0] = (cond_task_t){.domain = CDOM_THERMAL, .quantity = CTHERM_CHIP, .enabled = true,
                                     .action = CACTION_FAN, .fan_percent = 85, .threshold = 50,
                                     .duration = 2, .duration_unit = HOLD_SECONDS};
    sched_notify_tasks_changed();
    mock_chip_temp = 51;
    sched_tick(82000, &pm, true);
    mock_chip_temp = NAN;
    sched_tick(84000, &pm, true);
    assert(command == 0);
    mock_chip_temp = 50;
    sched_tick(86000, &pm, true);
    assert(command == 0);
    sched_tick(88000, &pm, true);
    assert(command == 85 && last_event.metric == EVENT_CHIP_TEMP && last_event.measured == 50);
    mock_chip_temp = 49;
    sched_tick(90000, &pm, true);
    assert(command == 0);
    cfg.cond_tasks[0].action = CACTION_SHUTDOWN;
    cfg.cond_tasks[0].compare = CCMP_LE;
    sched_notify_tasks_changed();
    sched_tick(92000, &pm, true);
    assert(sched_next_shutdown().source == STOP_CONDITION && sched_next_shutdown().seconds == 2);
    mock_chip_temp = NAN;
    sched_tick(94000, &pm, true);
    assert(sched_next_shutdown().source != STOP_CONDITION);
    mock_chip_temp = 45;
    sched_tick(95000, &pm, true);
    sched_tick(97000, &pm, true);
    assert(last_event.kind == EV_CONDITION && last_event.measured == 45 &&
           last_event.metric == (EVENT_CHIP_TEMP | EVENT_LE));
    advance(1);
    off();
    gpio[7] = 1;
    advance(101);
    assert(psu_ctrl_request_on());
    advance(110);
    assert(psu_ctrl_state() == PSU_STATE_ON);
    sched_init();
    cfg.cond_count = 1;
    cfg.cond_tasks[0] = (cond_task_t){.domain = CDOM_THERMAL, .quantity = CTHERM_CHIP, .enabled = true,
        .compare = CCMP_GT, .action = CACTION_FAN, .fan_percent = 50, .threshold = 55,
        .duration = 10, .duration_unit = HOLD_SECONDS};
    mock_chip_temp = 55;
    sched_tick(1000, &pm, true);
    sched_tick(11000, &pm, true);
    assert(!fan.rule);
    mock_chip_temp = 55.1f;
    sched_tick(12000, &pm, true);
    sched_tick(21000, &pm, true);
    assert(!fan.rule);
    sched_tick(22000, &pm, true);
    assert(fan.rule && command == 50 && last_event.metric == (EVENT_CHIP_TEMP | EVENT_GT));
    mock_chip_temp = 55;
    sched_tick(23000, &pm, true);
    assert(!fan.rule && command == 0);
    pmbus_data_t measured = pm;
    measured.val[VIN] = 230;
    measured.val[VOUT] = 12;
    measured.val[POUT] = 120;
    measured.val[PIN_W] = 140;
    measured.val[IOUT] = 10;
    measured.val[FAN1] = 18300;
    measured.energy_wh = 500;
    measured.input_wh = 750;
    measured.energy_ah = 42;
    measured.load = 25;
    measured.efficiency = 86;
    const float output[] = {12, 500, .5f, 42, 25, 86, 18300};
    const float input[] = {230, 750, .75f};
    cond_task_t probe = {0};
    for (int i = CQUANT_VOLTAGE; i <= CQUANT_RPM; ++i) {
        probe.quantity = i;
        probe.domain = CDOM_OUTPUT;
        assert(condition_value(&probe, &measured, NAN) == output[i-CQUANT_VOLTAGE]);
        probe.domain = CDOM_INPUT;
        if (i <= CQUANT_KWH) assert(condition_value(&probe, &measured, NAN) == input[i-CQUANT_VOLTAGE]);
        else assert(isnan(condition_value(&probe, &measured, NAN)));
    }
    probe.domain = CDOM_OUTPUT;
    probe.quantity = CQUANT_VOLTAGE;
    measured.vout_estimated = true;
    assert(isnan(condition_value(&probe, &measured, NAN)));
    cfg.cond_tasks[0].domain = CDOM_OUTPUT;
    cfg.cond_tasks[0].quantity = CQUANT_KWH;
    cfg.cond_tasks[0].threshold = .35f;
    cfg.cond_tasks[0].duration = 0;
    sched_tick(24000, &measured, true);
    assert(fan.rule && last_event.measured == .5f && last_event.metric == ((EVENT_OUTPUT_V + 2) | EVENT_GT));
    measured.val[POUT] = NAN;
    sched_tick(25000, &measured, true);
    assert(!fan.rule && command == 0);
    puts("PASS strict >55 C for 10s, 50% fan, extended metrics, invalidation and log encoding");
    puts("PASS chip temperature, missing samples, fan rollback and shutdown");
    puts("PASS fan policy, interpolation, sensor fallback, overlapping rules, duration, manual and retry");
    sched_init();
    cfg.cond_count = 1;
    cfg.cond_tasks[0] = (cond_task_t){.domain = CDOM_OUTPUT,
                                      .quantity = CQUANT_POWER,
                                      .compare = CCMP_LE,
                                      .threshold = 10,
                                      .duration = 1,
                                      .enabled = true};
    sched_init();
    sched_tick(1000, &pm, true);
    advance(1);
    assert(psu_ctrl_state() == PSU_STATE_ON);
    pm.val[POUT] = 3;
    sched_tick(32000, &pm, true);
    pm.val[POUT] = NAN;
    sched_tick(35000, &pm, true);
    pm.val[POUT] = 5;
    sched_tick(40000, &pm, true);
    sched_tick(96000, &pm, true);
    assert(sched_next_shutdown().source == STOP_CONDITION && sched_next_shutdown().seconds == 4);
    advance(1);
    assert(psu_ctrl_state() == PSU_STATE_ON);
    sched_tick(100000, &pm, true);
    assert(last_event.kind == EV_CONDITION && last_event.measured == 5 && last_event.metric == 11);
    cond_task_t seconds = {.duration = 3, .duration_unit = HOLD_SECONDS};
    assert(duration_seconds(&seconds) == 3);
    seconds.duration_unit = HOLD_HOURS;
    assert(duration_seconds(&seconds) == 10800);
    advance(1);
    off();
    cfg.cond_count = 0;
    date = (struct tm){.tm_year = 126, .tm_hour = 23, .tm_wday = 1};
    cfg.period_count = 1;
    cfg.period_tasks[0] = (period_task_t){.id = 2,
                                          .type = PTASK_PERIOD,
                                          .repeat = PREPEAT_WEEKLY,
                                          .weekdays = 2,
                                          .start_hour = 23,
                                          .end_hour = 2,
                                          .enabled = true};
    sched_tick(101000, &pm, false);
    assert(sched_next_shutdown().source == STOP_SYNC);
    sched_countdown_set(90);
    assert(sched_next_shutdown().source == STOP_COUNTDOWN && sched_next_shutdown().seconds == 90);
    sched_countdown_cancel();
    advance(10);
    off();
    clock_ready = true;
    sched_tick(102000, &pm, false);
    assert(sched_next_shutdown().source == STOP_TIMER && sched_next_shutdown().seconds == 10800);
    advance(10);
    assert(psu_ctrl_state() == PSU_STATE_ON);
    date.tm_hour = 2;
    date.tm_wday = 2;
    advance(70000);
    sched_tick(171000, &pm, true);
    advance(1);
    off();
    gpio[7] = 1;
    advance(101);
    assert(psu_ctrl_request_on());
    advance(110);
    psu_output_limit(1);
    assert(psu_limit_seconds() == 60);
    assert(sched_next_shutdown().source == STOP_LIMIT && sched_next_shutdown().seconds == 60);
    sched_countdown_set(5);
    assert(sched_next_shutdown().source == STOP_COUNTDOWN && sched_next_shutdown().seconds == 5);
    sched_countdown_cancel();
    advance(59999);
    psu_output_limit(1);
    assert(psu_limit_seconds() == 1 && gpio[1]);
    advance(1);
    psu_output_limit(1);
    assert(last_event.kind == EV_LIMIT);
    assert(psu_limit_reached() && psu_output_seconds() == 60);
    off();
    advance(1);
    off();
    gpio[7] = 0;
    advance(1);
    advance(101);
    assert(record == MEMORY_OFF);
    assert(!psu_boot_plan(true, POWER_RESTORE));
    assert(psu_boot_plan(true, POWER_START));
    record = MEMORY_ON;
    assert(!psu_boot_plan(false, POWER_START));
    record = MEMORY_ON;
    assert(!psu_boot_plan(true, POWER_STANDBY));
    record = MEMORY_ON;
    assert(psu_boot_plan(true, POWER_RESTORE) && record == MEMORY_OFF);
    psu_finish_startup();
    // USB only, interrupted reset and a fault arriving during release must all consume the hold.
    psu_boot_plan(true, POWER_STANDBY);
    for (int fast_boot = 0; fast_boot <= 1; fast_boot++) {
        startup_t usb = {.start = ms, .fast = fast_boot};
        gpio[0] = 0;
        assert(startup_step(&usb, ms + 120, true, false) == BOOT_DONE && usb.cancelled && !usb.reset);
        gpio[0] = 1;
        startup_t hold = {.start = ms, .fast = fast_boot};
        assert(startup_step(&hold, ms, true, false) == BOOT_RESET);
        assert(startup_step(&hold, ms + 5000, true, false) == BOOT_RELEASE);
        assert(startup_step(&hold, ms + 5001, false, false) == BOOT_RELEASE);
        gpio[0] = 0;
        assert(startup_step(&hold, ms + 5300, false, false) == BOOT_DONE && !hold.reset);
        gpio[0] = 1;
        off();
    }
    psu_inhibit_start();
    startup_t locked = {.start = ms};
    assert(startup_step(&locked, ms, true, false) == BOOT_DONE && locked.cancelled && !locked.reset);
    psu_ctrl_clear_fault();
    psu_finish_startup();
    startup_t fast = {.start = ms, .fast = true};
    assert(startup_step(&fast, ms+499, false, false) == BOOT_LOADING);
    assert(startup_step(&fast, ms+500, false, false) == BOOT_DONE);
    fast = (startup_t){.start = ms, .fast = true};
    assert(startup_step(&fast, ms+180, true, false) == BOOT_RESET);
    assert(startup_step(&fast, ms+500, false, false) == BOOT_LOADING && fast.ap_requested && fast.cancelled);
    telemetry_reset(&pm);
    pm.online = pm.status_valid = true;
    pm.status_word = 0x0842;
    pm.sampled_ms = ms;
    assert(psu_standby_io_begin());
    assert(!psu_ctrl_request_on() && !psu_maintenance_begin(MAINT_OTA));
    psu_standby_io_end();
    assert(sched_fan_standby(30) == ESP_OK && command == 30);
    fan_tick(ms, &pm, false, -1);
    assert(fan.standby && fan.sent == 30);
    cooling_t valley = cool;
    valley.source = 1;
    valley.speed[3] = valley.speed[5] = 100;
    valley.speed[4] = 20;
    pm.val[TEMP1] = 45;
    assert(curve_percent(&valley, &pm) == 60);
    assert(psu_auto_ready(&pm));
    gpio[5] = 0;
    assert(!psu_auto_ready(&pm));
    gpio[5] = 1;
    pm.status_word = 0xffff;
    assert(!psu_auto_ready(&pm));
    pm.status_word = 0x0842;
    pm.online = false;
    assert(!psu_auto_ready(&pm));
    pm.online = true;
    assert(psu_ctrl_request_on());
    gpio[7] = 1; advance(0); advance(100);
    gpio[0] = gpio[7] = 0; advance(0); advance(100);
    assert(psu_recovery_seconds() < 0 && record == MEMORY_ON); // disabled, no live restart
    gpio[0] = 1; advance(0); advance(100);
    psu_ctrl_request_off();
    assert(record == MEMORY_OFF);
    psu_ctrl_clear_fault();
    policy.ac_recover = 1;
    for (int i = 0; i < 6; i++) {
        assert(psu_ctrl_request_on());
        assert(record == MEMORY_LOCK);
        gpio[7] = 1;
        advance(0); advance(100);
        assert(record == MEMORY_ON);
        gpio[0] = gpio[7] = 0;
        advance(0); advance(100);
        assert(psu_ctrl_fault() == PSU_FAULT_AC_LOST && psu_recovery_seconds() == 0 && record == MEMORY_ON);
        off();
        gpio[0] = 1;
        advance(0); advance(100);
        pm.started_ms = pm.sampled_ms = ms;
        psu_supervise(&pm, false);
        assert(psu_recovery_seconds() == 5);
        advance(2000);
        psu_supervise(&pm, false);
        assert(psu_recovery_seconds() == 3 && strstr(psu_recovery_wait(), "PMBus"));
        pm.sampled_ms = ms;
        psu_supervise(&pm, false);
        advance(2999);
        pm.sampled_ms = ms;
        psu_supervise(&pm, false);
        assert(psu_recovery_seconds() == 1);
        off();
        if (i == 0) psu_ctrl_post_off();
        if (i == 1) policy.ac_recover = 0;
        if (i == 2) { pm.status_word = 0x4010; pm.status[ST_IOUT] = 0x40; }
        if (i == 3) { pm.status_word = 0x10; pm.status[ST_IOUT] = 0x80; }
        advance(1);
        psu_supervise(&pm, i == 4);
        assert(psu_recovery_seconds() == -1);
        if (i < 5) off();
        if (i == 2 || i == 3) {
            assert(record == (i == 2 ? MEMORY_OC_LV : MEMORY_OC));
            assert(!psu_boot_plan(true, POWER_START));
            psu_finish_startup();
            assert(psu_ctrl_fault() == (i == 2 ? PSU_FAULT_OC_LOW : PSU_FAULT_OVERCURRENT));
            pm.status_word = 0x0842; pm.status[ST_IOUT] = 0;
        }
        if (i == 5) {
            assert(psu_ctrl_state() == PSU_STATE_STARTING);
            gpio[7] = 1; advance(0); advance(100);
            assert(psu_ctrl_state() == PSU_STATE_ON && record == MEMORY_ON);
            gpio[0] = gpio[7] = 0; advance(0); advance(100);
            assert(psu_recovery_seconds() == 0 && record == MEMORY_ON);
            gpio[0] = 1; advance(0); advance(100);
            pm.started_ms = pm.sampled_ms = ms;
            psu_supervise(&pm, false);
            assert(psu_recovery_seconds() > 5 && strstr(psu_recovery_wait(), "保护"));
            off();
            advance(30000);
            pm.started_ms = pm.sampled_ms = ms;
            psu_supervise(&pm, false);
            assert(psu_ctrl_state() == PSU_STATE_STARTING);
            gpio[7] = 1; advance(0); advance(100);
            assert(psu_ctrl_state() == PSU_STATE_ON && record == MEMORY_ON);
            psu_ctrl_request_off();
            gpio[7] = 0; advance(0); advance(100);
        }
        policy.ac_recover = 1;
        psu_ctrl_clear_fault();
        if (i == 2 || i == 3) {
            assert(!psu_ctrl_request_on());
            advance(100);
            pm.sampled_ms = ms;
            psu_supervise(&pm, false);
            assert(psu_ctrl_state() == PSU_STATE_OFF);
        }
    }
    gpio[0] = 0; advance(0); advance(100);
    assert(psu_recovery_seconds() == -1 && record == MEMORY_OFF);
    gpio[0] = 1; advance(0); advance(100);
    pm.started_ms = pm.sampled_ms = ms;
    psu_supervise(&pm, false);
    assert(psu_ctrl_state() == PSU_STATE_OFF && record == MEMORY_OFF); off();
    assert(psu_ctrl_request_on());
    gpio[7] = 1; advance(0); advance(100);
    pm.status_word = 0x4000;
    pm.status[ST_IOUT] = 0xff;
    psu_supervise(&pm, false);
    assert(psu_ctrl_state() == PSU_STATE_ON);
    pm.status[ST_IOUT] = 0xc0;
    psu_supervise(&pm, false);
    off();
    assert(psu_ctrl_fault() == PSU_FAULT_OC_LOW && record == MEMORY_OC_LV);
    gpio[7] = 0; advance(0); advance(100);
    psu_ctrl_clear_fault();
    advance(100);
    pm.sampled_ms = ms;
    psu_supervise(&pm, false);
    assert(psu_ctrl_fault() == PSU_FAULT_OC_LOW);
    pm.status_word = 0x0842;
    pm.status[ST_IOUT] = 0;
    advance(100); pm.sampled_ms = ms;
    psu_supervise(&pm, false);
    assert(psu_ctrl_state() == PSU_STATE_OFF && record == MEMORY_OFF);
    policy.ac_delay = 0;
    assert(psu_ctrl_request_on());
    gpio[7] = 1; advance(0); advance(100);
    gpio[0] = gpio[7] = 0; advance(0); advance(100);
    gpio[0] = 1; advance(0); advance(100);
    pm.sampled_ms = ms;
    psu_supervise(&pm, false); off();
    assert(strstr(psu_recovery_wait(), "PMBus"));
    pm.started_ms = ms;
    pm.status_word = 0x284a;
    psu_supervise(&pm, false); off();
    assert(strstr(psu_recovery_wait(), "输入"));
    for (int i = 0; i < 4; ++i) {
        advance(1000); pm.started_ms = pm.sampled_ms = ms;
        psu_supervise(&pm, false); off();
        assert(!input_ack_count);
    }
    advance(1000); pm.started_ms = pm.sampled_ms = ms;
    psu_supervise(&pm, false); off();
    assert(input_ack_count == 1 && strstr(psu_recovery_wait(), "复核"));
    pm.status_word = 0x0842;
    psu_supervise(&pm, false); off();
    advance(100); pm.started_ms = pm.sampled_ms = ms;
    psu_supervise(&pm, false); off();
    assert(input_ack_count == 1 && strstr(psu_recovery_wait(), "输入"));
    pm.raw_mask |= 1u << VIN; pm.raw[VIN] = 230;
    pm.status[ST_INPUT] = pm.status[ST_VOUT] = pm.status[ST_TEMP] = 0;
    gpio[5] = 0; psu_supervise(&pm, false); off();
    assert(strstr(psu_recovery_wait(), "PS_INT"));
    gpio[5] = 1; psu_supervise(&pm, false);
    assert(psu_ctrl_state() == PSU_STATE_STARTING);
    psu_ctrl_request_off();
    fail_record = true;
    assert(!psu_ctrl_request_on() && psu_ctrl_fault() == PSU_FAULT_STORAGE);
    off();
    sched_countdown_set(1);
    ms += 999; sched_tick(ms, &pm, false);
    assert(s_cd_active);
    ms++; sched_tick(ms, &pm, false);
    assert(!s_cd_active && last_event.kind == EV_COUNTDOWN);
    shutdown_t next = {0};
    period_task_t plan = {.enabled = true, .type = PTASK_ON, .start_hour = 22, .end_hour = 2};
    date = (struct tm){.tm_hour = 1, .tm_min = 59, .tm_sec = 37, .tm_wday = 2};
    consider_timer(&next, &plan, &date, true);
    assert(next.source == STOP_NONE);
    plan.type = PTASK_PERIOD;
    consider_timer(&next, &plan, &date, true);
    assert(next.seconds == 86423); // not started yet
    plan.fired = true;
    consider_timer(&next, &plan, &date, true);
    assert(next.seconds == 23);
    plan = (period_task_t){.enabled = true, .type = PTASK_OFF, .start_hour = 2,
                            .repeat = PREPEAT_WEEKLY, .weekdays = 1 << 2};
    next = (shutdown_t){0};
    consider_timer(&next, &plan, &date, true);
    assert(next.seconds == 23);
    date.tm_hour = 2;
    next = (shutdown_t){0};
    consider_timer(&next, &plan, &date, true);
    assert(next.seconds == 7 * 86400 - (59 * 60 + 37));
    puts("PASS nearest shutdown, sync, countdown, limit, condition, weekly and overnight timer");
    puts("PASS AC recovery interlocks, cooldown, cancellation, overcurrent, cold boot, fast boot, memory");
    puts("PASS GPIO sequencing, debounce, interrupt, fault latch, OTA, condition timer, overnight schedule");
}
