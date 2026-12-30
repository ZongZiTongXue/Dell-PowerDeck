#include "pmbus.h"
#include "bus_guard.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "settings.h"
#include "trend.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PMBUS_TIMEOUT_MS 35

static const char *TAG = "pmbus";

static i2c_master_dev_handle_t s_dev;
static i2c_master_bus_handle_t s_bus;
static uint8_t s_addr7;
static pmbus_data_t s_last;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t s_task;
static pmbus_diag_t s_diag;

pmbus_diag_t pmbus_diagnostics(void)
{
    taskENTER_CRITICAL(&s_mux);
    pmbus_diag_t copy = s_diag;
    taskEXIT_CRITICAL(&s_mux);
    return copy;
}

// Bound optional reads on a slow bus. Always try the core measurements and STATUS_WORD.
static bool poll_budget(const pmbus_data_t *d)
{
    return (uint32_t)(esp_timer_get_time() / 1000) - d->started_ms < 270;
}

/* ---------------- low level ---------------- */

static esp_err_t read_byte(uint8_t reg, uint8_t *val)
{
    if (!s_dev || !val) {
        return ESP_ERR_INVALID_STATE;
    }
    return i2c_master_transmit_receive(s_dev, &reg, 1, val, 1, reg == 0x20 ? 100 : PMBUS_TIMEOUT_MS);
}

static esp_err_t read_word(uint8_t reg, uint16_t *val)
{
    if (!s_dev || !val) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t b[2] = {0, 0};
    esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, b, 2, reg == 0x8B ? 100 : PMBUS_TIMEOUT_MS);
    if (err == ESP_OK) {
        /* PMBus word = little endian: low byte first */
        *val = (uint16_t)b[0] | ((uint16_t)b[1] << 8);
    }
    return err;
}

static esp_err_t write_word(uint8_t reg, uint16_t val)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t b[3] = {reg, (uint8_t)(val & 0xFF), (uint8_t)(val >> 8)};
    return i2c_master_transmit(s_dev, b, 3, PMBUS_TIMEOUT_MS);
}

static esp_err_t send_cmd(uint8_t reg)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    return i2c_master_transmit(s_dev, &reg, 1, PMBUS_TIMEOUT_MS);
}

/* SMBus block read: [count][data...] */
static esp_err_t read_block_string(uint8_t reg, char *out, size_t out_size)
{
    if (!s_dev || !out || out_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    out[0] = '\0';
    uint8_t len = 0;
    esp_err_t err = read_byte(reg, &len);
    if (err != ESP_OK) {
        return err;
    }
    if (len == 0 || len > 32) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint8_t buf[33];
    err = i2c_master_transmit_receive(s_dev, &reg, 1, buf, (size_t)len + 1, PMBUS_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }
    const uint8_t *src;
    size_t n;
    if (buf[0] == len) {
        src = buf + 1; /* standard: count byte repeated */
        n = len;
    } else {
        src = buf; /* some units return data only */
        n = len;
    }
    if (n > out_size - 1) {
        n = out_size - 1;
    }
    for (size_t i = 0; i < n; ++i)
        out[i] = src[i] >= 32 && src[i] <= 126 ? (char)src[i] : '?';
    out[n] = '\0';
    /* strip trailing CR/LF/space since some PSUs pad strings */
    while (n > 0 && (out[n - 1] == '\r' || out[n - 1] == '\n' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
    return ESP_OK;
}

void pmbus_snapshot(pmbus_data_t *out)
{
    taskENTER_CRITICAL(&s_mux);
    *out = s_last;
    taskEXIT_CRITICAL(&s_mux);
    // A stalled bus must never provide authoritative input for automation.
    if (out->online && (uint32_t)(esp_timer_get_time() / 1000) - out->last_update_ms > 2500) {
        double energy = out->energy_wh, ah = out->energy_ah, input = out->input_wh;
        uint32_t polls = out->polls;
        telemetry_reset(out);
        out->address = s_addr7;
        out->energy_wh = energy;
        out->energy_ah = ah;
        out->input_wh = input;
        out->polls = polls;
    }
}

void pmbus_refresh(void)
{
    if (s_task) xTaskNotifyGive(s_task);
}

esp_err_t pmbus_clear_faults(void)
{
    if (!bus_enter()) return ESP_ERR_INVALID_STATE;
    esp_err_t e = send_cmd(0x03);
    bus_leave();
    pmbus_refresh();
    return e;
}

// CLEAR_FAULTS is global. Only acknowledge a residual, isolated input undervoltage
// after a real AC interruption on an identified D495E-S1. Never clear a mixed fault.
static bool input_only(const pmbus_data_t *d)
{
    int input = d->status[ST_INPUT], cml = d->status[ST_CML];
    float vin = linear11(d->raw[VIN]);
    return d->online && d->status_valid && (d->status_word & 0x2008) &&
           !(d->status_word & ~0x284au) && (d->status_word & 0x40) &&
           input > 0 && !(input & ~0x38) && d->status[ST_IOUT] == 0 &&
           d->status[ST_VOUT] == 0 && d->status[ST_TEMP] == 0 &&
           (!(d->status_word & 2) || (cml >= 0 && !(cml & ~0xc0))) &&
           (d->raw_mask & (1U << VIN)) && vin >= 100 && vin <= 240 &&
           voltage_profile(PROFILE_AUTO, d->mfr_model) == PROFILE_D495;
}

bool pmbus_ack_input_loss(const pmbus_data_t *sample)
{
    if (!input_only(sample) || !bus_enter()) return false;
    // Recheck at the point of use, under the same lock as the command.
    pmbus_data_t fresh = *sample;
    bool ok = read_word(0x88, &fresh.raw[VIN]) == ESP_OK;
    for (int i = ST_VOUT; ok && i <= ST_CML; ++i) {
        uint8_t value = 0;
        ok = read_byte(0x79 + i, &value) == ESP_OK;
        fresh.status[i] = value;
    }
    if (ok && read_word(0x79, &fresh.status_word) == ESP_OK && input_only(&fresh) &&
        psu_ctrl_fault() == PSU_FAULT_AC_LOST && psu_recovery_seconds() >= 0 &&
        psu_ctrl_ac_ok() && !psu_ctrl_pwr_ok() && !psu_maintenance()) {
        esp_err_t result = send_cmd(0x03);
        ESP_LOGW(TAG, "AC recovery: isolated input latch, CLEAR_FAULTS result %d", (int)result);
        (void)result;
        bus_leave();
        pmbus_refresh();
        return true; // one attempt even if the PSU did not ACK
    }
    bus_leave();
    return false;
}

// 0xff is the placeholder seen on unsupported registers. Never send a percentage to an RPM device.
fan_mode_t pmbus_fan_mode(const pmbus_data_t *d)
{
    if (d->fan_config >= 0 && d->fan_config != 0xff && (d->fan_config & 0x80))
        return d->fan_config & 0x40 ? FAN_RPM : FAN_PERCENT;
    // Use the physical model or explicit selection, never an inferred voltage candidate.
    if (voltage_profile(PROFILE_AUTO, d->mfr_model) == PROFILE_D495 || deck_get().profile == PROFILE_D495)
        return FAN_D495;
    return FAN_PROBE;
}

static bool fan_state_ok(bool standby)
{
    if (psu_maintenance()) return false;
    if (standby) return psu_ctrl_state() == PSU_STATE_OFF && psu_ctrl_ac_ok() && !psu_ctrl_pwr_ok();
    return psu_ctrl_state() == PSU_STATE_ON && psu_ctrl_pwr_ok();
}

static bool standby_ready(const pmbus_data_t *d)
{
    int cml = d->status[ST_CML];
    return d->status_valid && !(d->status_word & ~0x0842u) && !output_trip(d) &&
           !((d->status_word & 2) && cml > 0 && cml < 255 && (cml & 0x39)) &&
           !psu_ctrl_ps_int_low() && (uint32_t)(esp_timer_get_time() / 1000) - d->sampled_ms <= 1500;
}

static esp_err_t write_fan(uint8_t percent, bool standby)
{
    if (percent > 100) return ESP_ERR_INVALID_ARG;
    if (!fan_state_ok(standby) || !bus_enter()) return ESP_ERR_INVALID_STATE;
    pmbus_data_t d;
    pmbus_snapshot(&d);
    esp_err_t e = ESP_ERR_INVALID_STATE;
    // Do not establish a new standby override on an alarm. Allow returning control to the PSU.
    if (d.online && (!standby || !percent || standby_ready(&d))) {
        // Refresh a mode cached during standby. This one read does not enable the extended register set.
        uint8_t byte;
        if (read_byte(0x3A, &byte) == ESP_OK && byte != 0xff) d.fan_config = byte;
        fan_mode_t mode = pmbus_fan_mode(&d);
        if (mode == FAN_RPM)
            e = ESP_ERR_NOT_SUPPORTED;
        else if (mode == FAN_PROBE)
            e = ESP_ERR_INVALID_RESPONSE;
        else if (fan_state_ok(standby) && (!standby || !percent || standby_ready(&d))) {
            // v0.6.5 FAN_COMMAND_1: LINEAR11, exponent zero, low byte first.
            e = write_word(0x3B, percent);
        }
    }
    bus_leave();
    pmbus_refresh();
    return e;
}

esp_err_t pmbus_write_fan_percent(uint8_t percent)
{
    return write_fan(percent, false);
}

esp_err_t pmbus_write_standby_fan(uint8_t percent)
{
    if (!psu_standby_io_begin()) return ESP_ERR_INVALID_STATE;
    esp_err_t result = write_fan(percent, true);
    psu_standby_io_end();
    return result;
}

static int16_t byte_or_missing(uint8_t reg)
{
    uint8_t v;
    vTaskDelay(pdMS_TO_TICKS(1));
    return read_byte(reg, &v) == ESP_OK ? v : -1;
}

static bool sample_word(pmbus_data_t *d, int index, uint8_t reg, float offset)
{
    vTaskDelay(pdMS_TO_TICKS(1));
    uint16_t w;
    if (read_word(reg, &w) != ESP_OK) return false;
    d->raw_mask |= 1U << index;
    d->raw[index] = w;
    // Keep the unsupported-register sentinel in diagnostics, never use it as a cold sensor.
    if (((index >= TEMP1 && index <= TEMP3) || index == FAN1) && w == 0xffff) return false;
    if (index != VOUT) d->val[index] = linear11(w) - offset;
    if (index == MAX_POUT && !(d->val[index] >= 1 && d->val[index] <= 10000)) {
        d->val[index] = NAN;
        return false;
    }
    return true;
}

static void identity(pmbus_data_t *d, const pmbus_data_t *prev, bool refresh, bool ext)
{
    char *fields[] = {d->mfr_id, d->mfr_model, d->mfr_rev, d->mfr_serial, d->mfr_date, d->mfr_location};
    const char *old[] = {prev->mfr_id,     prev->mfr_model, prev->mfr_rev,
                         prev->mfr_serial, prev->mfr_date,  prev->mfr_location};
    const uint8_t regs[] = {0x99, 0x9A, 0x9B, 0x9E, 0x9D, 0x9C};
    for (int i = 0; i < (ext ? 6 : 4); ++i) {
        if (refresh) {
            if (!poll_budget(d)) break;
            vTaskDelay(pdMS_TO_TICKS(1));
            read_block_string(regs[i], fields[i], 33);
        } else
            memcpy(fields[i], old[i], 33);
    }
    // Cache copies cost no bus time. A slow ordinary poll must not discard the rating.
    if (!ext || (refresh && !poll_budget(d))) return;
    d->revision = refresh ? byte_or_missing(0x98) : prev->revision;
    d->capability = refresh ? byte_or_missing(0x19) : prev->capability;
    d->fan_config = refresh ? byte_or_missing(0x3A) : prev->fan_config;
    if (refresh) {
        const uint8_t fields_ext[] = {MIN_VIN, MAX_VIN, MAX_IIN, MAX_PIN, MAX_IOUT, MAX_POUT};
        const uint8_t regs_ext[] = {0xA0, 0xA1, 0xA2, 0xA3, 0xA6, 0xA7};
        for (unsigned i = 0; i < sizeof fields_ext && poll_budget(d); ++i)
            sample_word(d, fields_ext[i], regs_ext[i], 0);
    } else {
        for (int i = MAX_IOUT; i < CHANNEL_COUNT; ++i) {
            d->val[i] = prev->val[i];
            d->raw[i] = prev->raw[i];
            d->raw_mask |= prev->raw_mask & (1u << i);
        }
    }
}

// Called by the sole polling task while holding the shared OLED/PMBus lock.
// Reprobe only a nonresponding bus. A valid fault response is not a bus failure.
static bool repair_bus(const pmbus_data_t *d, uint32_t now)
{
    static unsigned misses, attempts;
    static uint32_t last;
    if (!psu_ctrl_ac_ok() || (d->raw_mask && !d->status_valid) || (d->status_valid && d->status_word != 0xffff)) {
        misses = attempts = 0;
        return false;
    }
    psu_state_t state = psu_ctrl_state();
    if (!s_bus || psu_maintenance() || psu_ctrl_pwr_ok() ||
        !(state == PSU_STATE_OFF || state == PSU_STATE_FAULT)) return false;
    // After three quick retries allow one guarded reprobe per 30 s until a reply.
    if (++misses < 2 || (attempts && now - last < (attempts >= 3 ? 30000u : 2500u))) return false;
    last = now;
    ++attempts;
    esp_err_t result = i2c_master_bus_reset(s_bus);
    if (result == ESP_OK) result = i2c_master_probe(s_bus, s_addr7, PMBUS_TIMEOUT_MS);
    ESP_LOGW(TAG, "I2C recovery %u, probe 0x%02x: %d", attempts, s_addr7, (int)result);
    return true;
}

static void poll_task(void *arg)
{
    pmbus_data_t d, prev;
    telemetry_reset(&prev);
    bool had_ext = false, was_running = false, deferred_id = false;
    uint32_t last_id = 0;
    for (;;) {
        int64_t start = esp_timer_get_time();
        deck_settings_t cfg = deck_get();
        if (!settings_lock()) continue;
        calibration_t cal = *settings_get_cal();
        settings_unlock();
        telemetry_reset(&d);
        d.address = s_addr7;
        d.polls = prev.polls + 1;
        d.last_update_ms = prev.last_update_ms;
        if (!bus_enter()) {
            taskENTER_CRITICAL(&s_mux);
            ++s_diag.lock_timeouts;
            taskEXIT_CRITICAL(&s_mux);
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        // Reproduce the original 0.6.5 order. An OLED frame must never split this group.
        bool running = psu_ctrl_state() == PSU_STATE_ON && psu_ctrl_pwr_ok();
        d.started_ms = (uint32_t)(esp_timer_get_time() / 1000);
        d.vout_mode = byte_or_missing(0x20);
        bool vout = sample_word(&d, VOUT, 0x8b, 0);
        bool iout = sample_word(&d, IOUT, 0x8c, cal.iout);
        bool t1 = sample_word(&d, TEMP1, 0x8d, cal.temp1);
        bool vin = sample_word(&d, VIN, 0x88, cal.vin);
        const struct {
            uint8_t index, reg;
            float offset;
        } reads[] = {{POUT, 0x96, cal.pout},   {PIN_W, 0x97, cal.pin},          {IIN, 0x89, cal.iin},
                     {TEMP2, 0x8e, cal.temp2}, {TEMP3, 0x8f, cfg.temp3_offset}, {FAN1, 0x90, 0}};
        if (vin || vout || iout || t1 || d.vout_mode >= 0)
            for (size_t i = 0; i < sizeof(reads) / sizeof(*reads); i++)
                d.failed += !sample_word(&d, reads[i].index, reads[i].reg, reads[i].offset);
        vTaskDelay(pdMS_TO_TICKS(1));
        d.status_valid = read_word(0x79, &d.status_word) == ESP_OK;
        d.online = d.status_valid || d.vout_mode >= 0 || vin || vout || iout || t1;
        if (d.online) {
            for (int i = 0; i < ST_COUNT; ++i) {
                d.status[i] = byte_or_missing(i ? 0x79 + i : 0x78);
                d.failed += d.status[i] < 0;
            }
            // Some supplies ACK with FF/0000 during ramp-up. Never replace a valid word by a failed retry.
            for (int n = 0; n < 2 && poll_budget(&d); n++) {
                bool suspect = running && vout && (d.raw[VOUT] == 0 || d.raw[VOUT] == 0xffff);
                if (!suspect && vout && d.vout_mode >= 0) break;
                ++d.vout_retries;
                vTaskDelay(pdMS_TO_TICKS(n ? 20 : 5));
                int mode = byte_or_missing(0x20);
                vTaskDelay(pdMS_TO_TICKS(1));
                uint16_t word;
                bool got = read_word(0x8b, &word) == ESP_OK;
                if (mode >= 0 && (d.vout_mode < 0 || d.vout_mode == 255 || (got && word && word != 0xffff)))
                    d.vout_mode = mode;
                if (got && (!vout || (word && word != 0xffff))) {
                    d.raw[VOUT] = word;
                    d.raw_mask |= 1u << VOUT;
                    vout = true;
                }
                if (!suspect && n == 0 && (!vout || d.vout_mode < 0)) break;
            }
            bool refresh = !prev.online || had_ext != cfg.extended ||
                           ((deferred_id || !prev.mfr_model[0]) && (uint32_t)(start / 1000) - last_id >=
                            (psu_recovery_seconds() >= 0 && psu_ctrl_ac_ok() ? 2500u : 60000u));
            identity(&d, &prev, refresh, cfg.extended);
            if (cfg.extended && !refresh && running && !was_running && poll_budget(&d)) {
                d.fan_config = byte_or_missing(0x3A);
                // Some supplies do not report the limit until PWR_OK. Retry once per start.
                if (!isfinite(d.val[MAX_POUT])) sample_word(&d, MAX_POUT, 0xA7, 0);
            }
            was_running = running;
            if (refresh) {
                last_id = (uint32_t)(start / 1000);
                deferred_id = !poll_budget(&d);
            }
            had_ext = cfg.extended;
            telemetry_voltage(&d, cfg.profile, cal.vout, cfg.linear_offset);
            voltage_fallback(&d, cfg.profile,
                             running && psu_ctrl_state() == PSU_STATE_ON && psu_ctrl_pwr_ok());
            d.failed += !vin + !vout + !d.status_valid + (d.vout_mode < 0) + !iout + !t1;
            if (cfg.extended && poll_budget(&d) && d.fan_config >= 0 && d.fan_config != 0xff) {
                if (d.fan_config & 0x08) sample_word(&d, FAN2, 0x91, 0);
                if (d.fan_config & 0x80) sample_word(&d, FAN_TARGET, 0x3B, 0);
            }
        } else
            d.failed = 6;
        bool repaired = repair_bus(&d, (uint32_t)(esp_timer_get_time() / 1000));
        bus_leave();
        if (d.polls == 1 || prev.vout_mode != d.vout_mode || prev.vout_retries != d.vout_retries)
            ESP_LOGI(TAG, "VOUT mode=%d raw=%u retry=%u result=%.3f %s", d.vout_mode, d.raw[VOUT],
                     d.vout_retries, (double)d.val[VOUT], voltage_note(&d));
        d.sampled_ms = (uint32_t)(esp_timer_get_time() / 1000);
        if (d.online) d.last_update_ms = d.sampled_ms;
        telemetry_derive(&d, &prev, cfg.rated_w);
        trend_add(d.sampled_ms, d.val[PIN_W], d.val[POUT]);
        taskENTER_CRITICAL(&s_mux);
        if (!d.online) ++s_diag.offline_polls;
        if (repaired) ++s_diag.resets;
        uint32_t elapsed = d.sampled_ms - d.started_ms;
        if (elapsed > s_diag.max_poll_ms) s_diag.max_poll_ms = elapsed;
        s_last = d;
        taskEXIT_CRITICAL(&s_mux);
        if (d.online != prev.online || d.polls == 1 || d.status_word != prev.status_word)
            ESP_LOGI(TAG, "0x%02X %s %s status=%s%04X failed=%lu", d.address, d.online ? "online" : "offline",
                     d.mfr_model, d.status_valid ? "" : "?", d.status_word, (unsigned long)d.failed);
        prev = d;
        int delay = (psu_ctrl_state() == PSU_STATE_ON ? PSU_TELEMETRY_ON_MS : PSU_TELEMETRY_OFF_MS) -
                    (int)((esp_timer_get_time() - start) / 1000);
        if (repaired) delay = 50;
        else if (psu_recovery_seconds() >= 0 && psu_ctrl_ac_ok() && delay > 350) delay = 350;
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(delay > 30 ? delay : 30));
    }
}

void pmbus_prepare(i2c_master_bus_handle_t bus)
{
    s_bus = bus;
    telemetry_reset(&s_last);
    s_last.address = s_addr7 = deck_get().address;
    if (!bus) {
        s_last.polls = 2;
        return;
    }
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = s_addr7,
        .scl_speed_hz = PMBUS_I2C_HZ,
    };
    esp_err_t e = i2c_master_bus_add_device(bus, &dev_cfg, &s_dev);
    if (e != ESP_OK) {
        s_last.polls = 2;
        return;
    }
    if (i2c_master_probe(bus, s_addr7, 100) == ESP_OK) {
        uint8_t mode;
        if (read_byte(0x20, &mode) == ESP_OK) ESP_LOGI(TAG, "Initial VOUT_MODE 0x%02X", mode);
    }
}
esp_err_t pmbus_start(void)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    if (xTaskCreate(poll_task, "pmbus", 6144, NULL, 3, &s_task) != pdPASS) {
        s_last.polls = 2;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void pmbus_status_to_str(uint16_t w, char *out, size_t out_size)
{
    if (!out || out_size == 0) {
        return;
    }
    out[0] = '\0';
    if (w == 0) {
        snprintf(out, out_size, "none");
        return;
    }
    static const struct {
        uint16_t bit;
        const char *name;
    } bits[] = {
        {1u << 15, "VOUT"},  {1u << 14, "IOUT"}, {1u << 13, "INPUT"},  {1u << 12, "MFR"},
        {1u << 11, "PG#"},   {1u << 10, "FANS"}, {1u << 9, "OTHER"},   {1u << 8, "UNKNOWN"},
        {1u << 7, "BUSY"},   {1u << 6, "OFF"},   {1u << 5, "VOUT_OV"}, {1u << 4, "IOUT_OC"},
        {1u << 3, "VIN_UV"}, {1u << 2, "TEMP"},  {1u << 1, "CML"},     {1u << 0, "OTHER_FAULT"},
    };
    size_t used = 0;
    for (size_t i = 0; i < sizeof(bits) / sizeof(bits[0]); i++) {
        if ((w & bits[i].bit) == 0) {
            continue;
        }
        int n = snprintf(out + used, out_size - used, "%s%s", used ? "," : "", bits[i].name);
        if (n < 0 || (size_t)n >= out_size - used) {
            break;
        }
        used += (size_t)n;
    }
}
