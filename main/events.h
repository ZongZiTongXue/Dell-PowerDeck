#pragma once
#include "telemetry.h"

#define EVENT_COUNT 50
// Old records use bits 0..2 for the input and bit 3 for <=. Keep that bit for old and new records.
enum { EVENT_LE = 8, EVENT_CHIP_TEMP = 16, EVENT_INPUT_V = 32, EVENT_OUTPUT_V = 48, EVENT_GT = 64 };
// Stored in NVS. Append new kinds without renumbering previous records.
enum { EV_NONE, EV_ALARM, EV_CONDITION, EV_FAN, EV_TIMER_OFF, EV_TIMER_ON, EV_COUNTDOWN,
       EV_LIMIT, EV_RECOVERED, EV_TIMEOUT, EV_FAN_FAILED, EV_CANCELLED, EV_RESTORED };
typedef struct {
    uint32_t utc, id; // raw alarm code or automation task ID
    float threshold, measured;
    uint16_t duration;
    uint8_t kind, unit, metric, fan;
} event_t;
typedef struct {
    event_t rows[EVENT_COUNT];
    uint8_t count;
} event_list_t;
void events_init(void);
void events_clear(bool errors);
void events_flush(uint32_t now);
uint32_t events_revision(void);
void events_read(bool errors, event_list_t *out);
void events_alarm(uint32_t alarm, const pmbus_data_t *d, bool alert);
void events_add(event_t e);
bool events_take(event_t *out);
bool event_sticky(const event_t *e);
void event_text(const event_t *e, char title[32], char detail[96]);
