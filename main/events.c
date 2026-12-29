#include "events.h"
#include "wifi_mgr.h"
#include "freertos/FreeRTOS.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

_Static_assert(sizeof(event_t) == 24, "event v1 layout");
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static const char *const keys[] = {"actions1", "faults1"};
static event_list_t lists[2];
static uint32_t rev, changed[2], saved[2], last_write[2];
static uint32_t previous[EVENT_COUNT];
static unsigned previous_count;
static event_t notice; // controller task only

void events_init(void)
{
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
        } else if (!ok || n != sizeof lists[i] || lists[i].count > EVENT_COUNT) {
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
    for (int i = 0; i < 2; ++i) {
        static event_list_t copy; // Single writer, keep the larger journal off its stack.
        taskENTER_CRITICAL(&lock);
        uint32_t id = changed[i];
        bool pending = id != saved[i] && (!lists[i].count || !last_write[i] || now - last_write[i] >= 3000);
        if (pending) copy = lists[i];
        taskEXIT_CRITICAL(&lock);
        if (!pending) continue;
        last_write[i] = now;
        nvs_handle_t h;
        if (nvs_open("d495e", NVS_READWRITE, &h) != ESP_OK) continue;
        if (nvs_set_blob(h, keys[i], &copy, sizeof copy) == ESP_OK && nvs_commit(h) == ESP_OK) saved[i] = id;
        nvs_close(h);
    }
}

void events_add(event_t e)
{
    time_t t = time(NULL);
    e.utc = wifi_mgr_clock_ready() && t >= 1704067200 ? (uint32_t)t : 0;
    bool errors = e.kind == EV_ALARM || e.kind == EV_TIMEOUT || e.kind == EV_FAN_FAILED;
    event_list_t *l = &lists[errors];
    taskENTER_CRITICAL(&lock);
    if (l->count < EVENT_COUNT) l->count++;
    memmove(l->rows + 1, l->rows, (l->count - 1) * sizeof e);
    l->rows[0] = e;
    changed[errors] = ++rev;
    taskEXIT_CRITICAL(&lock);
    if (e.kind != EV_ALARM && !event_sticky(&notice)) notice = e;
}

static bool contains(const uint32_t *codes, unsigned count, uint32_t code)
{
    const char *id = alarm_info(code).id;
    for (unsigned i = 0; i < count; i++)
        if (codes[i] == code || !strcmp(alarm_info(codes[i]).id, id)) return true;
    return false;
}

void events_alarm(uint32_t alarm, const pmbus_data_t *d, bool alert)
{
    uint32_t next[EVENT_COUNT] = {alarm};
    unsigned count = alarm != 0;
    // Keep distinct simultaneous PMBus details even when E003 owns the display.
    if (d && alarm) count += alarm_scan(d, alert, next + count, EVENT_COUNT - count);
    if (count == previous_count && !memcmp(previous, next, count * sizeof *next)) return;
    for (unsigned i = count; i-- > 0;) {
        if (!contains(next, i, next[i]) && !contains(previous, previous_count, next[i]))
            events_add((event_t){.kind = EV_ALARM, .id = next[i]});
    }
    memcpy(previous, next, count * sizeof *next);
    previous_count = count;
}

bool events_take(event_t *out)
{
    if (!notice.kind) return false;
    *out = notice;
    notice = (event_t){0};
    return true;
}
