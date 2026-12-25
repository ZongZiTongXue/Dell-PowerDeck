#include "startup.h"
#include "psu_ctrl.h"

// Only the main task owns the outputs during Loading. Faults preempt all boot gestures.
boot_phase_t startup_step(startup_t *b, uint32_t now, bool pressed, bool test)
{
    // Never let an interrupted hold reach BOOT_SAVED, even during the release debounce.
    if (psu_ctrl_fault() || (!psu_ctrl_ac_ok() && (pressed || b->key || b->reset))) {
        b->cancelled = true;
        b->reset = b->key = b->releasing = false;
        b->progress = 0;
        psu_ctrl_request_off();
        return BOOT_DONE;
    }
    if (pressed || b->reset) {
        if (!b->key) {
            b->key = b->cancelled = true;
            b->pressed = now;
            psu_ctrl_request_off();
        }
        if (pressed && now - b->pressed >= FACTORY_HOLD_MS) b->reset = true;
        if (b->reset) {
            if (pressed)
                b->releasing = false;
            else if (!b->releasing) {
                b->releasing = true;
                b->released = now;
            }
            b->progress = 100;
            return b->releasing && now - b->released >= 200 ? BOOT_SAVED : BOOT_RELEASE;
        }
        b->progress = (now - b->pressed) * 100 / FACTORY_HOLD_MS;
        return BOOT_RESET;
    }
    // A short tap during Loading can restore access without erasing credentials.
    if (b->key && now - b->pressed >= 50 && now - b->pressed < 800) b->ap_requested = true;
    b->key = false;
    uint32_t age = now - b->start;
    uint32_t duration = b->fast && !test && !b->cancelled ? 500 : START_SCREEN_MS;
    b->progress = age >= duration ? 100 : age * 100 / duration;
    if (test && !b->cancelled && psu_ctrl_state() != PSU_STATE_FAULT) {
        if (!b->active) {
            if (!psu_ctrl_request_on()) {
                b->cancelled = true;
                return BOOT_LOADING;
            }
            b->active = true;
        }
        if (psu_ctrl_state() == PSU_STATE_STARTING) return BOOT_WAIT;
        if (psu_ctrl_state() == PSU_STATE_ON) {
            if (!b->holding) {
                b->confirmed = now;
                b->holding = true;
            }
            if (now - b->confirmed < START_HOLD_MS) {
                b->progress = (now - b->confirmed) * 100 / START_HOLD_MS;
                return BOOT_HOLD;
            }
            psu_ctrl_request_off();
        }
        if (age < START_SCREEN_MS) return BOOT_PASS;
    }
    return age < duration ? BOOT_LOADING : BOOT_DONE;
}
