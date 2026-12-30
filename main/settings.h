#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define MAX_PERIOD_TASKS 8
#define MAX_COND_TASKS 4

/* period task types */
enum { PTASK_PERIOD = 0, PTASK_ON = 1, PTASK_OFF = 2 };
/* repeat type */
enum { PREPEAT_ONCE = 0, PREPEAT_DAILY = 1, PREPEAT_WEEKLY = 2 };
/* condition domain / quantity / compare */
enum { CDOM_INPUT = 0, CDOM_OUTPUT = 1, CDOM_THERMAL = 2 };
enum { CQUANT_CURRENT = 0, CQUANT_POWER = 1, CQUANT_VOLTAGE, CQUANT_WH, CQUANT_KWH,
       CQUANT_AH, CQUANT_LOAD, CQUANT_EFFICIENCY, CQUANT_RPM };
enum { CTHERM_MEAN, CTHERM_T1, CTHERM_T2, CTHERM_T3, CTHERM_CHIP };
enum { CCMP_GE = 0, CCMP_LE = 1, CCMP_GT = 2 };
enum { CACTION_SHUTDOWN = 0, CACTION_FAN = 1 };

typedef struct {
    uint32_t id;
    uint8_t type; /* PTASK_*                */
    uint8_t start_hour;
    uint8_t start_minute;
    uint8_t end_hour; /* only used by PTASK_PERIOD */
    uint8_t end_minute;
    uint8_t repeat;   /* PREPEAT_*              */
    uint8_t weekdays; /* bit0=Sunday .. bit6=Saturday (only PREPEAT_WEEKLY) */
    bool enabled;
    bool fired; /* one-shot already executed */
} period_task_t;

typedef struct {
    uint32_t id;
    uint8_t domain;   /* CDOM_*    */
    uint8_t quantity; /* CQUANT_* or thermal channel */
    uint8_t compare;  /* CCMP_*    */
    uint8_t action;   /* CACTION_* */
    float threshold;
    uint16_t duration;
    // Legacy enabled was a byte containing 0 or 1. Its upper bits default to minutes.
    uint8_t enabled : 1, duration_unit : 7;
    uint8_t fan_percent; /* 0 = system automatic */
} cond_task_t;
_Static_assert(sizeof(cond_task_t) == 16, "legacy condition layout");
enum { HOLD_MINUTES, HOLD_SECONDS, HOLD_HOURS };
static inline uint32_t duration_seconds(const cond_task_t *t)
{
    return (uint32_t)t->duration * (t->duration_unit == HOLD_HOURS ? 3600u :
                                   t->duration_unit == HOLD_SECONDS ? 1u : 60u);
}

#define SAVED_WIFI_MAX 5
typedef struct {
    char ssid[33];
    char pass[65];
} saved_wifi_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    bool wifi_enabled; /* station mode enable */
    saved_wifi_t router; /* same layout as the v3 SSID and password */
    bool ap_enabled;
    char ap_ssid[33];
    char ap_pass[65];
    uint8_t brightness; /* 0..100 */
    bool auto_power_on; /* turn PSU on at boot if AC_OK */
    uint8_t period_count;
    period_task_t period_tasks[MAX_PERIOD_TASKS];
    uint8_t cond_count;
    bool keep_ap; /* v3 reuses padding before the aligned task array */
    cond_task_t cond_tasks[MAX_COND_TASKS];
    uint32_t next_task_id;
    saved_wifi_t additional[SAVED_WIFI_MAX - 1]; /* v4 extends the original blob */
} app_settings_t;

#define SETTINGS_MAGIC 0x44343935u /* 'D495' */
#define SETTINGS_VERSION 4

bool panel_id(char out[33], const char *model, const char mac[13]);
void panel_ssid(char out[33], const char *base, unsigned tail, const char *id, const char mac[13]);
const saved_wifi_t *router_at(const app_settings_t *cfg, unsigned i);
bool router_update(app_settings_t *cfg, const char *ssid, const char *pass, bool forget);

/* Offset calibration, stored separately in NVS (key "cal") so the size of
 * app_settings_t does not change.  Value = measured_pmbus_value - offset. */
typedef struct {
    float vout;  /* V   default 0.383 (Dell READ_VOUT calibration) */
    float iout;  /* A   */
    float vin;   /* V   */
    float iin;   /* A   */
    float pout;  /* W   */
    float pin;   /* W   */
    float temp1; /* C   */
    float temp2; /* C   */
} calibration_t;

calibration_t *settings_get_cal(void);
bool settings_save_cal(void);

void settings_init(void);
app_settings_t *settings_get(void);
bool settings_save(void);
bool settings_factory_reset(void);

/* The settings struct is shared with the HTTP task; use these around
 * read-modify-write sequences (settings_get() alone is fine for plain reads). */
bool settings_lock(void);
bool settings_try_lock(void);
// Settings and event journal writes. Counters live only in RAM.
bool settings_write_blob(const char *key, const void *data, size_t length);
uint32_t settings_write_count(void);
uint32_t settings_write_failures(void);
void settings_unlock(void);

// v2 extensions have their own NVS key. Keep the two 0.x blobs ABI-compatible.
enum {
    PAGE_HOME,
    PAGE_ENERGY,
    PAGE_THERMAL,
    PAGE_STATUS,
    PAGE_ID,
    PAGE_NET,
    PAGE_INPUT,
    PAGE_OUTPUT,
    PAGE_SYSTEM,
    PAGE_ABOUT,
    PAGE_VOLTAGE,
    PAGE_SESSION,
    PAGE_COUNT
};
enum { STYLE_SPLIT, STYLE_METER, STYLE_WINDOW, STYLE_PIXEL, STYLE_MATRIX, STYLE_FLOW, STYLE_COUNT };
enum {
    KEY_NEXT,
    KEY_STYLE,
    KEY_PREV,
    KEY_HOME,
    KEY_STATUS,
    KEY_NET,
    KEY_NONE,
    KEY_INPUT,
    KEY_OUTPUT,
    KEY_SYSTEM,
    KEY_ABOUT,
    KEY_VOLTAGE,
    KEY_SESSION,
    KEY_COUNT
};
enum { PROFILE_AUTO, PROFILE_D495, PROFILE_LINEAR, PROFILE_RAW, PROFILE_COUNT };
// Two independent idle policies in the original NVS byte. Old values keep output awake.
enum { SAVER_AWAKE, SAVER_FACE, SAVER_BLANK, SAVER_DRIFT, SAVER_ORIGINAL, SAVER_ROAM, SAVER_MIX, SAVER_ZZZ, SAVER_COUNT };
static inline uint8_t saver_standby(uint8_t modes) { return modes & 15; }
static inline uint8_t saver_running(uint8_t modes) { return modes >> 4; }
typedef struct {
    uint8_t version, style, start_page, click, double_click, scroll_speed;
    uint16_t hold_ms, cycle_s, dim_s, rated_w;
    uint8_t address, profile, extended, self_test;
    uint8_t triple_click, suffix_len; // Reuses both padding bytes from v1.
    float temp3_offset, linear_offset;
    uint16_t saver_s, max_minutes;
    uint8_t saver_mode; // low nibble: standby, high nibble: output running
    uint8_t radio_tag, tx_dbm, standby_eco; // previously tail padding in the 36-byte v2 blob
    uint8_t boot_mode, fast_boot, ac_recover, ac_delay;
    uint8_t oled_color; // Browser rendering of physical panel: yellow/blue, blue, white.
    uint8_t oled_fast, web_slow, web_direct; // v4 uses the three former padding bytes.
    uint16_t saver_on_s; // v5: independent output idle timer (seconds)
} deck_settings_t;

enum { DECK_VERSION = 5 };

enum { POWER_STANDBY, POWER_START, POWER_RESTORE };
// Only the controller task updates the last confirmed state. Never write on each poll.
enum { MEMORY_OFF, MEMORY_ON, MEMORY_LOCK, MEMORY_OC, MEMORY_OC_LV };
uint8_t power_memory_read(void);
bool power_memory_save(uint8_t state);

bool radio_power_valid(int dbm);
deck_settings_t deck_get(void);
bool deck_save(const deck_settings_t *next);
bool deck_valid(const deck_settings_t *v);
void deck_load(bool legacy);

#define DEFAULT_PAGE_ORDER                                                                                   \
    {PAGE_HOME, PAGE_OUTPUT, PAGE_INPUT, PAGE_SESSION, PAGE_VOLTAGE, PAGE_THERMAL,                            \
     PAGE_ENERGY, PAGE_STATUS, PAGE_NET, PAGE_ID, PAGE_SYSTEM, PAGE_ABOUT}
typedef struct {
    uint8_t ids[PAGE_COUNT];
} page_order_t;
page_order_t page_order_get(void);
bool page_order_save(page_order_t order);

// Separate versioned NVS blob. Do not grow the legacy settings structs.
#define COOL_POINTS 10
#define COOL_VERSION 3
enum { COOL_AUTO, COOL_FIXED, COOL_CURVE };
typedef struct {
    uint8_t version, mode, source, fixed; // source 0 = hottest available, 1..3 = T1..T3
    uint8_t temp[COOL_POINTS], speed[COOL_POINTS];
} cooling_t;
// The scheduler and web task share the settings lock.
const cooling_t *cooling_get(void);
bool cooling_valid(const cooling_t *c);
bool cooling_save(const cooling_t *c);
