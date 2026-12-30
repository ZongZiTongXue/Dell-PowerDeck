// Exercise complete poll cycles with deterministic SMBus replies and an IDF temperature sensor double.
#include <setjmp.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "settings.h"
#include "psu_ctrl.h"
typedef int esp_err_t, portMUX_TYPE, temperature_sensor_config_t;
typedef void *i2c_master_bus_handle_t, *i2c_master_dev_handle_t, *TaskHandle_t, *temperature_sensor_handle_t;
typedef struct {
    int dev_addr_length, device_address, scl_speed_hz;
} i2c_device_config_t;
typedef struct {
    unsigned revision;
} esp_chip_info_t;
typedef struct {
    const char *version, *time, *date, *idf_ver;
} esp_app_desc_t;
typedef int SemaphoreHandle_t;
#define xSemaphoreTake(a, b) 1
#define xSemaphoreGive(a) ((void)0)
#define i2c_master_probe(...) 0
#define ESP_OK 0
#define ESP_ERR_INVALID_STATE 1
#define ESP_ERR_INVALID_ARG 2
#define ESP_ERR_INVALID_RESPONSE 3
#define ESP_ERR_NOT_SUPPORTED 4
#define ESP_ERR_NO_MEM 5
#define I2C_ADDR_BIT_LEN_7 7
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(x) (x)
#define taskENTER_CRITICAL(x) ((void)(x))
#define taskEXIT_CRITICAL(x) ((void)(x))
#define portMUX_INITIALIZER_UNLOCKED 0
#define ESP_LOGI(...)
#define ESP_LOGW(...)
#define xTaskNotifyGive(x) ((void)(x))
#define i2c_master_bus_add_device(...) ESP_OK
static int mode_byte, tx_result, tx_count, ack_count;
static bool residual;
static uint8_t sent[3];
static int i2c_master_transmit(void *dev, const uint8_t *data, size_t size, int timeout)
{
    if (size == 1 && *data == 0x03) { ++ack_count; return ESP_OK; }
    ++tx_count;
    assert(size == 3);
    memcpy(sent, data, 3);
    return tx_result;
}
#define xTaskCreate(...) pdPASS
static uint32_t now;
static jmp_buf done;
static int cycle;
static int64_t esp_timer_get_time(void)
{
    return (int64_t)now * 1000;
}
static void vTaskDelay(int ticks)
{
    now += ticks;
}
void trend_add(uint32_t stamp_ms, float pin, float pout)
{
    (void)stamp_ms;
    (void)pin;
    (void)pout;
}
static deck_settings_t cfg;
static calibration_t cal = {.vout = .383f};
deck_settings_t deck_get(void)
{
    return cfg;
}
calibration_t *settings_get_cal(void)
{
    return &cal;
}
bool settings_lock(void)
{
    return true;
}
void settings_unlock(void)
{
}
static psu_state_t supply = PSU_STATE_ON;
static bool ready = true, ac = true;
static int resets;
static int i2c_master_bus_reset(void *bus) { assert(bus); ++resets; return ESP_OK; }
bool psu_ctrl_ac_ok(void) { return ac; }
bool psu_ctrl_ps_int_low(void) { return false; }
int psu_recovery_seconds(void) { return residual ? 0 : -1; }
psu_fault_t psu_ctrl_fault(void) { return residual ? PSU_FAULT_AC_LOST : PSU_FAULT_NONE; }
maintenance_t psu_maintenance(void) { return MAINT_NONE; }
bool psu_standby_io_begin(void) { return supply == PSU_STATE_OFF; }
void psu_standby_io_end(void) {}
psu_state_t psu_ctrl_state(void)
{
    return supply;
}
bool psu_ctrl_pwr_ok(void)
{
    return ready;
}
static void ulTaskNotifyTake(int, int);
static unsigned reads[256];
static int i2c_master_transmit_receive(void *dev, const uint8_t *cmd, int cmdlen, uint8_t *data, size_t n,
                                       int timeout)
{
    unsigned reg = cmd[0];
    ++reads[reg];
    if (cycle == 10 || cycle == 11) now += 15; // Slow but successful replies. Always collect fault detail.
    if (reg == 0x20 || reg == 0x8b) {
        assert(timeout >= 100);
        if (cycle == 0 && reads[reg] == 1) return 1;
        if ((cycle == 1 && reg == 0x8b) || (cycle == 2 && reg == 0x20)) return 1;
    }
    if (cycle == 3) return 1;
    memset(data, 0, n);
    switch (reg) {
    case 0x79:
        if (residual) { data[0] = 0x4a; data[1] = 0x28; }
        break;
    case 0x7c:
        if (residual) data[0] = 0x10;
        break;
    case 0x3a:
        if (mode_byte < 0) return 1;
        data[0] = mode_byte;
        break;
    case 0x9a:
        if (cycle == 4) return 1;
        data[0] = 8;
        if (n > 1) memcpy(data + 1, cycle >= 8 ? "TEST PSU" : "D495E S1", 8);
        break;
    case 0xa7:
        assert(cfg.extended && n == 2);
        data[0] = ready ? 0x26 : 0xff; // LINEAR11 550 * 2 = 1100 W after PWR_OK
        data[1] = ready ? 0x0a : 0xff;
        break;
    case 0x20:
        assert(n == 1);
        data[0] = cycle >= 5 ? 255 : 0xdf;
        break;
    case 0x8b:
        assert(n == 2);
        if ((cycle == 5 && reads[reg] < 3) || cycle == 6) break;
        data[0] = cycle == 7 ? 0x8c : 0x84;
        data[1] = 0x18;
        break;
    case 0x8c:
        data[0] = (cycle == 7 || cycle == 1) ? 0 : 10;
        break;
    case 0x96:
        data[0] = 124;
        break;
    case 0x88:
        data[0] = 230;
        break;
    case 0x8d:
    case 0x8e:
    case 0x8f:
        if (reg == 0x8f && cycle == 2) memset(data, 0xff, n);
        else data[0] = 30 + reg - 0x8d;
        break;
    }
    return ESP_OK;
}
#include "pmbus.c"
static void ulTaskNotifyTake(int clear, int ticks)
{
    pmbus_data_t d;
    pmbus_snapshot(&d);
    if (cycle != 3)
        assert(d.val[VIN] == 230 && d.val[TEMP1] == 30 && d.val[TEMP2] == 31 &&
               (cycle == 2 ? isnan(d.val[TEMP3]) && d.raw[TEMP3] == 0xffff : d.val[TEMP3] == 32));
    if (cycle != 3) assert(d.val[POUT] == 124);
    if (cycle == 0) {
        assert(reads[0x20] == 2 && reads[0x8b] == 2 && d.raw[VOUT] == 6276);
        assert(fabsf(d.val[VOUT] - 12.22f) < .001f && !d.vout_estimated && isfinite(d.output_sense));
    } else if (cycle == 1) {
        assert(reads[0x8b] == 2 && d.online && !(d.raw_mask & (1u << VOUT)) && isnan(d.val[VOUT]) &&
               !output_missing(&d));
    } else if (cycle == 2 || cycle == 4) {
        assert(d.vout_estimated && isnan(d.output_sense) && fabsf(d.val[VOUT] - 12.22f) < .001f);
        if (cycle == 2) assert(d.vout_mode == -1);
        if (cycle == 4) {
            assert(!d.mfr_model[0]);
            cfg.profile = PROFILE_D495;
        }
    } else if (cycle == 3) {
        assert(!d.online && isnan(d.val[VOUT]) && !d.raw_mask);
    } else if (cycle == 5) {
        assert(reads[0x8b] == 3 && d.vout_retries == 2 && d.vout_mode == 255 &&
               fabsf(d.val[VOUT] - 12.22f) < .001f && !d.vout_estimated);
    } else if (cycle == 6) {
        assert(d.raw[VOUT] == 0 && d.vout_mode == 255 && !d.vout_estimated && d.val[VOUT] == 0 &&
               d.output_sense == 0);
    } else if (cycle == 7) {
        assert(!reads[0xa7] && isnan(d.rating) && isnan(d.load));
        assert(d.raw[VOUT] == 6284 && d.vout_mode == 255 && fabsf(d.val[VOUT] - 12.227f) < .0001f &&
               !d.vout_estimated);
        cfg.profile = PROFILE_RAW;
        cfg.extended = true;
        ready = false;
    } else if (cycle == 8) {
        assert(reads[0xa7] == 1 && d.raw[MAX_POUT] == 0xffff && isnan(d.val[MAX_POUT]) && isnan(d.load));
        ready = true;
    } else if (cycle == 9) {
        assert(reads[0xa7] == 1 && d.rating == 1100 && d.rating_source == RATING_PMBUS);
        assert(fabsf(d.load - 12400.0f / 1100) < .001f);
    } else if (cycle == 10) {
        assert(!reads[0xa7] && d.rating == 1100);
        cfg.extended = false;
    } else {
        assert(!reads[0xa7] && isnan(d.rating));
        assert(reads[0x79] && reads[0x7b] && reads[0x81] && !reads[0x99]);
        assert(pmbus_diagnostics().max_poll_ms >= 270);
        assert(d.online && isnan(d.val[VOUT]) && d.raw[VOUT] == 6276);
        now += 2501;
        pmbus_snapshot(&d);
        assert(!d.online && !d.raw_mask);
        longjmp(done, 1);
    }
    cycle++;
    now += ticks;
    memset(reads, 0, sizeof reads);
}
#define TEMPERATURE_SENSOR_CONFIG_DEFAULT(a, b) 1
#define temperature_sensor_install(cfg, h) (*(h) = (void *)1, ESP_OK)
#define temperature_sensor_enable(h) ESP_OK
#define temperature_sensor_uninstall(h) ESP_OK
#define esp_chip_info(p) ((p)->revision = 4)
#define esp_get_free_heap_size() 123456
static esp_app_desc_t app = {"2.2.0", "17:52:10", "Dec 22 2026", "v6.1"};
#define esp_app_get_description() (&app)
static float test_temp;
static int temperature_sensor_get_celsius(void *h, float *result)
{
    *result = test_temp;
    return test_temp == 0 ? 1 : 0;
}
#include "system_info.c"
int main(void)
{
    s_dev = (void *)1;
    if (!setjmp(done)) poll_task(NULL);
    // No extension sampling, real legacy command bytes and no implicit fan writes.
    telemetry_reset(&s_last);
    s_last.online = true;
    s_last.last_update_ms = now;
    cfg.profile = PROFILE_AUTO;
    strcpy(s_last.mfr_model, "D495E-S1");
    mode_byte = -1;
    assert(tx_count == 0 && !cfg.extended);
    assert(pmbus_write_fan_percent(60) == ESP_OK && tx_count == 1 && sent[0] == 0x3b && sent[1] == 60 &&
           sent[2] == 0);
    mode_byte = 255;
    assert(pmbus_write_fan_percent(65) == ESP_OK && sent[1] == 65);
    mode_byte = 192;
    assert(pmbus_write_fan_percent(60) == ESP_ERR_NOT_SUPPORTED);
    mode_byte = 255;
    s_last.mfr_model[0] = 0;
    assert(pmbus_write_fan_percent(60) == ESP_ERR_INVALID_RESPONSE);
    cfg.profile = PROFILE_D495;
    assert(pmbus_write_fan_percent(70) == ESP_OK);
    cfg.profile = PROFILE_AUTO;
    mode_byte = 128;
    assert(pmbus_write_fan_percent(80) == ESP_OK && sent[1] == 80);
    assert(pmbus_write_fan_percent(0) == ESP_OK && pmbus_write_fan_percent(101) != ESP_OK);
    supply = PSU_STATE_OFF;
    assert(pmbus_write_fan_percent(75) != ESP_OK);
    supply = PSU_STATE_ON;
    ready = false;
    assert(pmbus_write_fan_percent(75) != ESP_OK);
    ready = true;
    s_last.online = false;
    assert(pmbus_write_fan_percent(75) != ESP_OK && tx_count == 5);
    s_last.online = true;
    tx_result = 99;
    assert(pmbus_write_fan_percent(75) == 99 && tx_count == 6);
    tx_result = 0; supply = PSU_STATE_OFF; ready = false; mode_byte = 255;
    strcpy(s_last.mfr_model, "D495E-S1");
    s_last.status_valid = true; s_last.status_word = 0x0842;
    s_last.sampled_ms = s_last.last_update_ms = now;
    assert(pmbus_write_standby_fan(30) == ESP_OK && sent[1] == 30);
    assert(pmbus_write_standby_fan(0) == ESP_OK && !sent[1]);
    ready = true;
    assert(pmbus_write_standby_fan(30) != ESP_OK);
    s_bus = (void*)1;
    s_last.status_valid = false;
    for (int i = 0; i < 3; ++i) assert(!repair_bus(&s_last, now));
    ready = false; ac = false;
    for (int i = 0; i < 3; ++i) assert(!repair_bus(&s_last, now));
    ac = true;
    assert(!repair_bus(&s_last, now) && repair_bus(&s_last, now));
    assert(!repair_bus(&s_last, now+1000));
    for (int i = 1; i <= 5; ++i) repair_bus(&s_last, now + i*2500);
    assert(resets == 3);
    assert(!repair_bus(&s_last, now + 34999));
    assert(repair_bus(&s_last, now + 35000) && resets == 4);
    s_last.raw_mask = 1u << VIN;
    assert(!repair_bus(&s_last, now + 65000) && !repair_bus(&s_last, now + 65001));
    assert(pmbus_diagnostics().offline_polls == 1 && !pmbus_diagnostics().lock_timeouts);
    s_last.status_valid = true; s_last.status_word = 0x284a;
    assert(!repair_bus(&s_last, now+66000));
    residual = true;
    s_last.status[ST_INPUT] = 0x10;
    s_last.status[ST_IOUT] = s_last.status[ST_VOUT] = s_last.status[ST_TEMP] = s_last.status[ST_CML] = 0;
    s_last.raw_mask = 1u << VIN; s_last.raw[VIN] = 30;
    assert(!pmbus_ack_input_loss(&s_last));
    s_last.raw[VIN] = 230; s_last.status[ST_TEMP] = 0x80;
    assert(!pmbus_ack_input_loss(&s_last));
    s_last.status[ST_TEMP] = 0; s_last.status_word |= 0x10;
    assert(!pmbus_ack_input_loss(&s_last));
    s_last.status_word = 0x284a;
    assert(pmbus_ack_input_loss(&s_last) && ack_count == 1);
    residual = false;
    puts(
        "PASS 0x3B D495 legacy command, optional config, RPM rejection, OFF, PG, offline and write failures");
    system_info_init();
    assert(isnan(system_info_get().chip_temp));
    test_temp = 41.5f;
    system_info_tick(0);
    system_info_tick(1999);
    system_info_t sample = system_info_get();
    assert(sample.temp_seq == 1 && sample.chip_temp == 41.5f && !strcmp(sample.chip, "ESP32-C3 r0.4"));
    test_temp = 0;
    system_info_tick(2000);
    assert(isnan(system_info_get().chip_temp));
    test_temp = 90;
    system_info_tick(4000);
    assert(isnan(system_info_get().chip_temp));
    test_temp = 48.1f;
    system_info_tick(6000);
    assert(system_info_get().chip_temp == test_temp && system_info_get().temp_seq == 4);
    sample = system_info_get();
    assert(sample.temp_count == 2 && sample.chip_min == 41.5f && sample.chip_max == 48.1f &&
           fabsf(sample.chip_mean - 44.8f) < .001f);
    puts("PASS full poll: 0x8B/0x20 retries, no stale voltage, unplug, identity failure, T1-T3, chip "
         "cadence/range");
}
