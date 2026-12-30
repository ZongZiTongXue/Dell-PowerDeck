#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include "settings.h"
#include "psu_ctrl.h"

// Earliest pending stop. A clock-based task cannot predict a deadline before sync.
typedef enum { STOP_NONE, STOP_SYNC, STOP_COUNTDOWN, STOP_TIMER, STOP_CONDITION, STOP_LIMIT } stop_source_t;
typedef struct {
    stop_source_t source;
    uint32_t seconds;
} shutdown_t;

// The index also identifies the raw word. Missing measurements are NAN, never zero.
enum {
    VIN,
    IIN,
    VOUT,
    IOUT,
    PIN_W,
    POUT,
    TEMP1,
    TEMP2,
    TEMP3,
    FAN1,
    FAN2,
    FAN_TARGET,
    MAX_IOUT,
    MAX_POUT,
    MIN_VIN,
    MAX_VIN,
    MAX_IIN,
    MAX_PIN,
    CHANNEL_COUNT
};
enum { ST_BYTE, ST_VOUT, ST_IOUT, ST_INPUT, ST_TEMP, ST_CML, ST_OTHER, ST_MFR, ST_FANS, ST_COUNT };
typedef enum { RATING_UNKNOWN, RATING_MANUAL, RATING_PMBUS, RATING_MODEL, RATING_CONFLICT } rating_source_t;
typedef struct {
    rating_source_t rating_source;
    bool online, status_valid, vout_estimated, vout_ratio;
    uint8_t address, profile, vout_retries;
    uint32_t last_update_ms, started_ms, sampled_ms, failed, polls;
    int16_t vout_mode, revision, capability, fan_config, status[ST_COUNT];
    uint16_t status_word, raw[CHANNEL_COUNT];
    uint32_t raw_mask;
    float val[CHANNEL_COUNT], output_sense, efficiency, loss, load, peak, rating;
    double energy_wh, energy_ah, input_wh;
    char mfr_id[33], mfr_model[33], mfr_rev[33], mfr_serial[33], mfr_date[33], mfr_location[33];
} pmbus_data_t;

psu_fault_t output_trip(const pmbus_data_t *d);
bool psu_auto_ready(const pmbus_data_t *d);
void psu_supervise(const pmbus_data_t *d, bool cancel);
void telemetry_reset(pmbus_data_t *d);
int vout_exp(int mode);
float linear11(uint16_t raw);
float decode_voltage(uint16_t raw, int mode, int profile);
int voltage_profile(int setting, const char *model);
void telemetry_voltage(pmbus_data_t *d, int setting, float dell_offset, float linear_offset);
void voltage_fallback(pmbus_data_t *d, int setting, bool running);
const char *voltage_note(const pmbus_data_t *d);
void telemetry_derive(pmbus_data_t *d, const pmbus_data_t *prev, uint16_t rated_w);
bool output_missing(const pmbus_data_t *d);
#define ALARM_CAP 56
uint8_t alarm_load_bits(uint32_t code, const pmbus_data_t *d);
void alarm_hint(char out[96], uint32_t code, uint8_t bits);
unsigned alarm_collect(uint32_t primary, const pmbus_data_t *d, bool alert, uint32_t codes[ALARM_CAP]);
unsigned alarm_scan(const pmbus_data_t *d, bool alert, uint32_t *codes, unsigned capacity);
uint32_t alarm_code(const pmbus_data_t *d, psu_fault_t fault, bool alert);
typedef struct {
    const char *id, *reason, *hint;
} alarm_info_t;
alarm_info_t alarm_info(uint32_t code);
