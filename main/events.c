#include "events.h"
#include "settings.h"
#include "wifi_mgr.h"
#include "freertos/FreeRTOS.h"
#include "nvs.h"
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

_Static_assert(sizeof(event_t) == 24, "event v1 layout");
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static const char *const keys[] = {"actions1", "faults1"};
static event_list_t lists[2];
static uint32_t rev, changed[2], saved[2], last_write[2];
#define BASE_BYTES offsetof(event_list_t, samples)
_Static_assert(BASE_BYTES == 1204 && sizeof(fault_sample_t) == 40, "journal layout");
static uint32_t previous[ALARM_CAP];
// Controller only. Keep raw poll peaks even if protection removes the load before the alarm poll.
static struct { uint32_t stamp; float watts; } recent[16];
static unsigned head, used;
static unsigned previous_count;
static event_t notice; // controller task only

void events_init(void)
{
    previous_count = head = used = 0;
    memset(lists, 0, sizeof lists);
    nvs_handle_t h;
    if (nvs_open("d495e", NVS_READONLY, &h) != ESP_OK) return;
    for (int i = 0; i < 2; ++i) {
        size_t n = sizeof lists[i];
        bool ok = nvs_get_blob(h, keys[i], &lists[i], &n) == ESP_OK;
        // v3.4 stored 20 records followed by a byte count and 3 padding bytes.
        if (ok && n == 20 * sizeof(event_t) + 4) {
            uint8_t count = ((uint8_t *)&lists[i])[20 * sizeof(event_t)];
            memset(lists[i].rows + 20, 0, sizeof lists[i] - 20 * sizeof(event_t));
            lists[i].count = count <= 20 ? count : 0;
        } else if (!ok || (n != BASE_BYTES && n != sizeof lists[i]) || lists[i].count > EVENT_COUNT) {
            memset(&lists[i], 0, sizeof lists[i]);
        }
    }
    nvs_close(h);
}

void events_clear(bool errors)
{
    taskENTER_CRITICAL(&lock);
    memset(&lists[errors], 0, sizeof lists[errors]);
    changed[errors] = ++rev;
    taskEXIT_CRITICAL(&lock);
}

uint32_t events_revision(void)
{
    taskENTER_CRITICAL(&lock);
    uint32_t v = rev;
    taskEXIT_CRITICAL(&lock);
    return v;
}

void events_read(bool errors, event_list_t *out)
{
    taskENTER_CRITICAL(&lock);
    *out = lists[errors];
    taskEXIT_CRITICAL(&lock);
}

// Single low-priority writer. Never hold the spinlock over flash operations.
void events_flush(uint32_t now)
{
    static bool retry[2];
    for (int i = 0; i < 2; ++i) {
        // A failed clear leaves count == 0. Do not retry on every OLED frame.
        if (retry[i] && now - last_write[i] < 30000) continue;
        static event_list_t copy; // Single writer, keep the larger journal off its stack.
        taskENTER_CRITICAL(&lock);
        uint32_t id = changed[i];
        bool pending = id != saved[i] && (!lists[i].count || !last_write[i] || now - last_write[i] >= 3000);
        if (pending) copy = lists[i];
        taskEXIT_CRITICAL(&lock);
        if (!pending) continue;
        last_write[i] = now;
        retry[i] = !settings_write_blob(keys[i], &copy, i ? sizeof copy : BASE_BYTES);
        if (!retry[i]) saved[i] = id;
    }
}

static void record(event_t e, const fault_sample_t *sample)
{
    time_t t = time(NULL);
    e.utc = wifi_mgr_clock_ready() && t >= 1704067200 ? (uint32_t)t : 0;
    bool errors = e.kind == EV_WIFI_FAILED || e.kind == EV_ALARM || e.kind == EV_TIMEOUT || e.kind == EV_FAN_FAILED;
    event_list_t *l = &lists[errors];
    taskENTER_CRITICAL(&lock);
    if (l->count < EVENT_COUNT) l->count++;
    memmove(l->rows + 1, l->rows, (l->count - 1) * sizeof e);
    l->rows[0] = e;
    if (errors) {
        memmove(l->samples + 1, l->samples, (l->count - 1) * sizeof *sample);
        l->samples[0] = sample ? *sample : (fault_sample_t){0};
    }
    changed[errors] = ++rev;
    taskEXIT_CRITICAL(&lock);
    if (e.kind != EV_WIFI_FAILED && e.kind != EV_ALARM && !event_sticky(&notice)) notice = e;
}

void events_add(event_t e) { record(e, NULL); }

static uint32_t quantize(float value, unsigned scale, uint32_t missing)
{
    float n = roundf(value * scale);
    return isfinite(n) && n >= 0 && n < (float)missing ? (uint32_t)n : missing;
}

static void remember(const pmbus_data_t *d, uint32_t now)
{
    unsigned cap = sizeof recent / sizeof *recent;
    if (used && now - recent[(head + cap - 1) % cap].stamp > 2000) used = 0;
    if (!d || !d->online || !(d->val[POUT] >= 0) || !isfinite(d->val[POUT]) || now - d->sampled_ms > 2000) return;
    if (used && recent[(head + cap - 1) % cap].stamp == d->sampled_ms) return;
    recent[head].stamp = d->sampled_ms;
    recent[head].watts = d->val[POUT];
    head = (head + 1) % cap;
    if (used < cap) ++used;
}

static fault_sample_t snapshot(const pmbus_data_t *d, uint32_t now)
{
    fault_sample_t s = {.present = 1, .peak_dw = UINT32_MAX};
    float peak = -1;
    unsigned cap = sizeof recent / sizeof *recent;
    for (unsigned i = 0; i < used; i++) {
        unsigned k = (head + cap - 1 - i) % cap;
        uint32_t age = now - recent[k].stamp;
        if (age <= 2000 && recent[k].watts > peak) {
            peak = recent[k].watts;
            s.peak_dw = quantize(peak, 10, UINT32_MAX);
            s.peak_age_ms = age;
        }
    }
    if (!d || !d->online || now - d->sampled_ms > 2500) return s;
    s.online = 1;
    s.age_ms = now - d->sampled_ms;
    s.estimated = d->vout_estimated;
    s.word_valid = d->status_valid;
    s.word = d->status_word;
    s.rating_w = quantize(d->rating, 1, UINT16_MAX);
    s.pin_dw = quantize(d->val[PIN_W], 10, UINT32_MAX);
    s.pout_dw = quantize(d->val[POUT], 10, UINT32_MAX);
    s.vin_dv = quantize(d->val[VIN], 10, UINT16_MAX);
    s.vout_cv = quantize(d->val[VOUT], 100, UINT16_MAX);
    s.iin_ca = quantize(d->val[IIN], 100, UINT16_MAX);
    s.iout_ca = quantize(d->val[IOUT], 100, UINT16_MAX);
    s.rpm = quantize(d->val[FAN1], 1, UINT16_MAX);
    for (int i = 0; i < 3; ++i) {
        float t = roundf(d->val[TEMP1 + i] * 10);
        s.temp_dc[i] = t > INT16_MIN && t <= INT16_MAX ? (int16_t)t : INT16_MIN;
    }
    return s;
}

void events_failure(event_t e, const pmbus_data_t *d, uint32_t now)
{
    remember(d, now);
    fault_sample_t sample = snapshot(d, now);
    record(e, &sample);
}

static bool contains(const uint32_t *codes, unsigned count, uint32_t code)
{
    const char *id = alarm_info(code).id;
    for (unsigned i = 0; i < count; i++)
        if (codes[i] == code || !strcmp(alarm_info(codes[i]).id, id)) return true;
    return false;
}

bool events_alarm(uint32_t alarm, const pmbus_data_t *d, bool alert, uint32_t now, alarm_cursor_t *cursor)
{
    remember(d, now);
    uint32_t next[ALARM_CAP];
    unsigned count = alarm_collect(alarm, d, alert, next);
    bool added = false;
    if (count != previous_count || memcmp(previous, next, count * sizeof *next)) {
        fault_sample_t sample = snapshot(d, now);
        for (unsigned i = count; i-- > 0;) {
            if (contains(previous, previous_count, next[i])) continue;
            record((event_t){.kind = EV_ALARM, .id = next[i],
                             .metric = alarm_load_bits(next[i], d)}, &sample);
            added = true;
        }
        memcpy(previous, next, count * sizeof *next);
        previous_count = count;
    }
    // Presentation only. Key handling and recovery continue to use the primary fault.
    if (added || cursor->count != count || (count && cursor->code != next[cursor->index])) {
        *cursor = (alarm_cursor_t){.since = now, .count = count};
    } else if (count > 1 && now - cursor->since >= 3000) {
        cursor->index = (cursor->index + 1) % count;
        cursor->since = now;
    }
    cursor->code = count ? next[cursor->index] : 0;
    return added;
}

bool events_take(event_t *out)
{
    if (!notice.kind) return false;
    *out = notice;
    notice = (event_t){0};
    return true;
}
