#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PSU_STATE_OFF = 0,  /* PS_ON / PS_KILL transistors off -> PSU off        */
    PSU_STATE_STARTING, /* both asserted, waiting for PWR_OK                 */
    PSU_STATE_ON,       /* PWR_OK high                                       */
    PSU_STATE_FAULT,    /* latched fault, outputs already released           */
} psu_state_t;

typedef enum {
    PSU_FAULT_NONE = 0,
    PSU_FAULT_START_TIMEOUT, /* PWR_OK did not rise within timeout           */
    PSU_FAULT_PWR_OK_LOST,   /* PWR_OK dropped while ON                      */
    PSU_FAULT_AC_LOST,       /* AC_OK dropped while starting / ON            */
    PSU_FAULT_OUTPUT_LOST,   /* PMBus says OFF / VOUT~0 while PWR_OK says OK */
    PSU_FAULT_OTHER,
    PSU_FAULT_OVERCURRENT,
    PSU_FAULT_OC_LOW,
    PSU_FAULT_INTERLOCK,
    PSU_FAULT_STORAGE,
} psu_fault_t;

void psu_ctrl_init(void);
/* call frequently (every main-loop pass) */
void psu_ctrl_tick(void);

/* short press handler */
bool psu_ctrl_request_on(void);  /* returns true if accepted             */
void psu_ctrl_request_off(void); /* stop output, preserve a latched fault */
void psu_ctrl_clear_fault(void); /* FAULT -> OFF                          */

psu_state_t psu_ctrl_state(void);
psu_fault_t psu_ctrl_fault(void);
const char *psu_ctrl_state_str(psu_state_t st);
const char *psu_ctrl_fault_str(psu_fault_t f);

bool psu_ctrl_ac_ok(void);
bool psu_ac_qualified(void);
bool psu_ctrl_pwr_ok(void);
bool psu_ctrl_ps_int_low(void);

/* Deferred requests: safe to call from the web server / scheduler.
 * They are consumed by psu_ctrl_tick() in the main loop. */
void psu_ctrl_post_on(void);
void psu_ctrl_post_off(void);
void psu_ctrl_post_clear_faults(void);

/* Cross-check from PMBus telemetry: PSU reports output OFF (or VOUT ~ 0)
 * while the state machine is ON because PWR_OK reads high.  Releases the
 * outputs and latches PSU_FAULT_OUTPUT_LOST.  No-op outside ON. */
void psu_ctrl_report_output_lost(void);

/* PS_INT_L alert latch + falling-edge event from the GPIO ISR */
bool psu_ctrl_alert(void);
void psu_ctrl_clear_alert(void);
bool psu_ctrl_take_int_event(void);

typedef enum { MAINT_NONE, MAINT_REBOOT, MAINT_OTA } maintenance_t;
bool psu_maintenance_begin(maintenance_t action);
void psu_maintenance_end(void);
maintenance_t psu_maintenance(void);
bool psu_standby_io_begin(void);
void psu_standby_io_end(void);

void psu_output_limit(uint16_t minutes);
uint32_t psu_limit_seconds(void);
// Seconds in the current or most recent confirmed output session. UINT32_MAX = none.
uint32_t psu_output_seconds(void);
void psu_finish_startup(void);
bool psu_boot_plan(bool cold, unsigned mode);
void psu_inhibit_start(void);
// -1 idle, 0 waiting for AC, positive seconds before a single restart.
int psu_recovery_seconds(void);
const char *psu_recovery_wait(void);
bool psu_limit_reached(void);
