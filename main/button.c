#include "button.h"

enum { DEBOUNCE_MS = 20, MULTI_MS = 320, HOLD_PREVIEW_MS = 350, REARM_MS = 200 };

button_event_t button_update(button_t *b, bool pressed, uint32_t now, uint16_t hold_ms)
{
    if (pressed != b->raw) {
        b->raw = pressed;
        b->changed = now;
    }
    if (b->blocked) {
        // A release glitch during a hold must never toggle power again.
        if (!pressed && now - b->changed >= REARM_MS) b->blocked = b->down = false;
        return BTN_NONE;
    }
    if (b->clicks && !b->down && now - b->released >= MULTI_MS &&
        (!pressed || b->changed - b->released >= MULTI_MS)) {
        button_event_t ev = b->clicks == 1 ? BTN_CLICK : BTN_DOUBLE;
        b->clicks = 0;
        return ev;
    }
    if (pressed != b->down && now - b->changed >= DEBOUNCE_MS) {
        b->down = pressed;
        if (pressed) {
            b->pressed = b->changed;
        } else {
            b->released = b->changed;
            // Use the release edge, excluding debounce time. A cancelled hold
            // also consumes any earlier taps in this gesture.
            if (b->released - b->pressed >= HOLD_PREVIEW_MS) {
                b->clicks = 0;
                return BTN_NONE;
            }
            if (++b->clicks == 3) {
                b->clicks = 0;
                return BTN_TRIPLE;
            }
        }
    }
    if (b->down && pressed && now - b->pressed >= hold_ms) {
        b->blocked = true;
        b->clicks = 0;
        return BTN_HOLD;
    }
    return BTN_NONE;
}

uint8_t button_progress(const button_t *b, uint32_t now, uint16_t hold_ms)
{
    uint32_t n = now - b->pressed;
    if (!b->raw || !b->down || b->blocked || n < HOLD_PREVIEW_MS || !hold_ms) return 0;
    return n >= hold_ms ? 100 : (uint8_t)(n * 100u / hold_ms);
}
