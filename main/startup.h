#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { START_SCREEN_MS = 3500, START_HOLD_MS = 500, FACTORY_HOLD_MS = 5000 };
typedef enum {
    BOOT_DONE,
    BOOT_LOADING,
    BOOT_WAIT,
    BOOT_HOLD,
    BOOT_PASS,
    BOOT_RESET,
    BOOT_RELEASE,
    BOOT_SAVED,
    BOOT_FAILED
} boot_phase_t;
typedef struct {
    uint32_t start, confirmed, pressed, released;
    bool active, holding, key, cancelled, reset, releasing, ap_requested, fast;
    uint8_t progress;
} startup_t;
boot_phase_t startup_step(startup_t *b, uint32_t now, bool pressed, bool test);
