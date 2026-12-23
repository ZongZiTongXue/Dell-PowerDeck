#include "trend.h"

#include <math.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

#define TREND_CAPACITY 360

static trend_point_t s_points[TREND_CAPACITY];
static size_t s_head;
static size_t s_count;
static uint32_t s_last_ms;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

void trend_add(uint32_t stamp_ms, float pin, float pout)
{
    if (!isfinite(pin) && !isfinite(pout)) return;
    taskENTER_CRITICAL(&s_mux);
    if (s_count && (uint32_t)(stamp_ms - s_last_ms) < 900u) {
        taskEXIT_CRITICAL(&s_mux);
        return;
    }
    s_points[s_head] = (trend_point_t){.stamp_ms = stamp_ms, .pin = pin, .pout = pout};
    s_head = (s_head + 1) % TREND_CAPACITY;
    if (s_count < TREND_CAPACITY) s_count++;
    s_last_ms = stamp_ms;
    taskEXIT_CRITICAL(&s_mux);
}

size_t trend_copy(trend_point_t *out, size_t cap, uint32_t now_ms, uint32_t window_ms)
{
    if (!out || !cap) return 0;
    size_t n = 0;
    taskENTER_CRITICAL(&s_mux);
    const uint32_t start = now_ms - window_ms;
    const size_t first = (s_head + TREND_CAPACITY - s_count) % TREND_CAPACITY;
    for (size_t i = 0; i < s_count && n < cap; i++) {
        const trend_point_t p = s_points[(first + i) % TREND_CAPACITY];
        if ((int32_t)(p.stamp_ms - start) >= 0) out[n++] = p;
    }
    taskEXIT_CRITICAL(&s_mux);
    return n;
}
