#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { BTN_NONE, BTN_CLICK, BTN_DOUBLE, BTN_TRIPLE, BTN_HOLD } button_event_t;
typedef struct {
    bool raw, down, blocked;
    uint8_t clicks;
    uint32_t changed, pressed, released;
} button_t;

button_event_t button_update(button_t *b, bool pressed, uint32_t now, uint16_t hold_ms);
uint8_t button_progress(const button_t *b, uint32_t now, uint16_t hold_ms);
