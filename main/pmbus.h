#pragma once
#include "driver/i2c_master.h"
#include "telemetry.h"

typedef struct {
    uint32_t offline_polls, resets, lock_timeouts, max_poll_ms;
} pmbus_diag_t;
pmbus_diag_t pmbus_diagnostics(void);
void pmbus_prepare(i2c_master_bus_handle_t bus);
esp_err_t pmbus_start(void);
void pmbus_snapshot(pmbus_data_t *out);
void pmbus_refresh(void);
esp_err_t pmbus_clear_faults(void);
bool pmbus_ack_input_loss(const pmbus_data_t *sample);
typedef enum { FAN_PROBE, FAN_PERCENT, FAN_D495, FAN_RPM } fan_mode_t;
fan_mode_t pmbus_fan_mode(const pmbus_data_t *d);
esp_err_t pmbus_write_fan_percent(uint8_t percent);
esp_err_t pmbus_write_standby_fan(uint8_t percent);
void pmbus_status_to_str(uint16_t status_word, char *out, size_t out_size);
