#pragma once

#include <stddef.h>
#include <stdint.h>

/* A small in-RAM history is enough for the web chart and keeps sampling
 * independent from whether a browser is open. Values may be NAN when a
 * channel was unavailable. */
typedef struct {
    uint32_t stamp_ms;
    float pin;
    float pout;
} trend_point_t;

void trend_add(uint32_t stamp_ms, float pin, float pout);
size_t trend_copy(trend_point_t *out, size_t cap, uint32_t now_ms, uint32_t window_ms);
