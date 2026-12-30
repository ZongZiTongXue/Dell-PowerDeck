#pragma once
#include "telemetry.h"

#define EVENT_COUNT 50
// Old records use bits 0..2 for the input and bit 3 for <=. Keep that bit for old and new records.
enum { EVENT_LE = 8, EVENT_CHIP_TEMP = 16, EVENT_INPUT_V = 32, EVENT_OUTPUT_V = 48, EVENT_GT = 64 };
// Stored in NVS. Append new kinds without renumbering previous records.
enum { EV_NONE, EV_ALARM, EV_CONDITION, EV_FAN, EV_TIMER_OFF, EV_TIMER_ON, EV_COUNTDOWN,
       EV_LIMIT, EV_RECOVERED, EV_TIMEOUT, EV_FAN_FAILED, EV_CANCELLED, EV_RESTORED, EV_WIFI_FAILED };
// Local codes are outside the ESP-IDF Wi-Fi reason byte range.
enum { NET_TIMEOUT = 301, NET_DHCP = 302, NET_DRIVER = 303 };
const char *wifi_failure_text(unsigned reason);
typedef struct {
    uint32_t utc, id; // raw alarm code or automation task ID
    float threshold, measured;
    uint16_t duration;
    uint8_t kind, unit, metric, fan; // EV_ALARM uses metric for simultaneous load status bits.
} event_t;
// NVS extension after the original 50 rows. Missing values have explicit sentinels.
typedef struct {
    uint32_t pin_dw, pout_dw, peak_dw;
    uint16_t vin_dv, iin_ca, vout_cv, iout_ca, rpm, rating_w, word, peak_age_ms, age_ms;
    int16_t temp_dc[3];
    uint8_t present, online, estimated, word_valid;
} fault_sample_t;
typedef struct {
    uint32_t code, since;
    uint8_t index, count;
} alarm_cursor_t;
typedef struct {
    event_t rows[EVENT_COUNT];
    uint8_t count;
    uint8_t reserved[3];
    fault_sample_t samples[EVENT_COUNT];
} event_list_t;
void events_init(void);
void events_clear(bool errors);
void events_flush(uint32_t now);
uint32_t events_revision(void);
void events_read(bool errors, event_list_t *out);
bool events_alarm(uint32_t alarm, const pmbus_data_t *d, bool alert, uint32_t now, alarm_cursor_t *cursor);
void events_add(event_t e);
void events_failure(event_t e, const pmbus_data_t *d, uint32_t now);
bool events_take(event_t *out);
bool event_sticky(const event_t *e);
void event_text(const event_t *e, char title[32], char detail[96]);
