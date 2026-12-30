#include "settings.h"

#include <string.h>
#include <stddef.h>
#include <stdatomic.h>
#include <stdio.h>
#include <ctype.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "settings";
static const char *NVS_NS = "d495e";
static const char *NVS_KEY = "cfg";

static app_settings_t s_cfg;
static calibration_t s_cal;
static bool s_cal_loaded;
static SemaphoreHandle_t s_mutex;

static void cal_defaults(void)
{
    memset(&s_cal, 0, sizeof(s_cal));
    s_cal.vout = 0.383f; /* original D495E-S1 calibration */
}

static void set_defaults(app_settings_t *c)
{
    memset(c, 0, sizeof(*c));
    c->magic = SETTINGS_MAGIC;
    c->version = SETTINGS_VERSION;
    c->wifi_enabled = true; /* Auto mode starts AP only until a router is configured. */
    c->ap_enabled = true;
    c->ap_ssid[0] = 0; // Empty means use the permanent device ID.
    c->ap_pass[0] = '\0'; /* open hotspot: no password */
    c->brightness = 80;
    c->auto_power_on = false;
    c->period_count = 0;
    c->cond_count = 1;
    c->cond_tasks[0] = (cond_task_t){.id = 1, .domain = CDOM_THERMAL, .quantity = CTHERM_CHIP,
        .compare = CCMP_GT, .threshold = 55, .duration = 10, .duration_unit = HOLD_SECONDS,
        .action = CACTION_FAN, .fan_percent = 50, .enabled = 1};
    c->next_task_id = 2;
}

// Reserve five SSID bytes for the separator and the SoftAP MAC suffix.
// Keep the fallback transient so USB-only setup cannot bind an unknown model.
bool panel_id(char out[33], const char *model, const char mac[13])
{
    char name[28] = {0};
    unsigned n = 0;
    bool meaningful = false;
    for (const unsigned char *p = (const unsigned char *)model; *p && n < sizeof name - 1; ++p) {
        if (*p == '?') break; // PMBus reader substitutes '?' for invalid characters.
        if (*p <= ' ' || *p > '~') continue;
        if (isalnum(*p)) meaningful = true;
        name[n++] = (char)*p;
    }
    bool valid = meaningful && strcmp(name, "UNKNOWN") && strcmp(name, "N/A");
    snprintf(out, 33, "%s_%.4s", valid ? name : "Dell-PowerDeck", mac + 8);
    return valid;
}

void panel_ssid(char out[33], const char *base, unsigned tail, const char *id, const char mac[13])
{
    if (!*base || (tail == 4 && !strcmp(base, "Dell-PowerDeck"))) {
        strlcpy(out, id, 33);
    } else if (tail && tail <= 12 && strlen(base) + 1 + tail <= 32) {
        snprintf(out, 33, "%s_%s", base, mac + 12 - tail);
    } else {
        strlcpy(out, base, 33);
    }
}

const saved_wifi_t *router_at(const app_settings_t *cfg, unsigned i)
{
    return i == 0 ? &cfg->router : &cfg->additional[i - 1];
}

static saved_wifi_t *router_slot(app_settings_t *cfg, unsigned i)
{
    return i == 0 ? &cfg->router : &cfg->additional[i - 1];
}

// A missing password keeps the existing credential only for an exact SSID match.
bool router_update(app_settings_t *cfg, const char *ssid, const char *pass, bool forget)
{
    if (!ssid || !*ssid || strlen(ssid) > 32 ||
        (pass && *pass && (strlen(pass) < 8 || strlen(pass) > 63))) return false;
    for (unsigned i = 0; i < SAVED_WIFI_MAX; i++) {
        saved_wifi_t *slot = router_slot(cfg, i);
        if (*slot->ssid && strcmp(slot->ssid, ssid)) continue;
        if (forget) {
            if (!*slot->ssid) return false;
            for (; i + 1 < SAVED_WIFI_MAX; i++) *router_slot(cfg, i) = *router_at(cfg, i + 1);
            memset(router_slot(cfg, i), 0, sizeof *slot);
        } else {
            if (!*slot->ssid) strlcpy(slot->ssid, ssid, sizeof slot->ssid);
            if (pass) {
                memset(slot->pass, 0, sizeof slot->pass);
                strlcpy(slot->pass, pass, sizeof slot->pass);
            }
        }
        return true;
    }
    return false;
}

static void cooling_load(void);
static void page_order_load(void);
void settings_init(void)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }
    bool loaded = false;
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err == ESP_OK) {
        size_t sz = sizeof(s_cfg);
        memset(&s_cfg, 0, sizeof s_cfg);
        err = nvs_get_blob(h, NVS_KEY, &s_cfg, &sz);
        bool legacy = sz == offsetof(app_settings_t, additional) && s_cfg.version <= 3;
        if (err == ESP_OK && (legacy || sz == sizeof(s_cfg)) && s_cfg.magic == SETTINGS_MAGIC) {
            loaded = true;
            ESP_LOGI(TAG, "settings loaded from NVS (v%u, period=%u cond=%u)", (unsigned)s_cfg.version,
                     (unsigned)s_cfg.period_count, (unsigned)s_cfg.cond_count);
        }
        nvs_close(h);
    }
    if (!loaded) {
        set_defaults(&s_cfg);
        ESP_LOGI(TAG, "using default settings (model-based AP, open)");
        settings_save();
    } else if (s_cfg.version < SETTINGS_VERSION) {
        // Preserve any password already configured by the owner.
        if (s_cfg.version < 3) s_cfg.keep_ap = false;
        if (!*s_cfg.router.ssid) memset(&s_cfg.router, 0, sizeof s_cfg.router);
        s_cfg.version = SETTINGS_VERSION;
        settings_save();
        ESP_LOGI(TAG, "settings migrated to v%u", SETTINGS_VERSION);
    }
    /* ---- calibration (separate NVS blob, key "cal") ---- */
    s_cal_loaded = false;
    cal_defaults();
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t csz = sizeof(s_cal);
        if (nvs_get_blob(h, "cal", &s_cal, &csz) == ESP_OK && csz == sizeof(s_cal)) {
            s_cal_loaded = true;
        }
        nvs_close(h);
    }
    if (!s_cal_loaded) {
        cal_defaults();
        settings_save_cal();
        ESP_LOGI(TAG, "calibration defaults written (vout offset 0.383 V)");
    } else {
        ESP_LOGI(TAG, "calibration loaded: vout=%.3f iout=%.3f vin=%.3f iin=%.3f", s_cal.vout, s_cal.iout,
                 s_cal.vin, s_cal.iin);
    }

    deck_load(loaded);
    page_order_load();
    cooling_load();
    /* sanity clamps in case of corrupted blob */
    if (s_cfg.period_count > MAX_PERIOD_TASKS) s_cfg.period_count = MAX_PERIOD_TASKS;
    if (s_cfg.cond_count > MAX_COND_TASKS) s_cfg.cond_count = MAX_COND_TASKS;
    if (s_cfg.brightness > 100) s_cfg.brightness = 100;
    if (s_cfg.next_task_id == 0) s_cfg.next_task_id = 1;
}

app_settings_t *settings_get(void)
{
    return &s_cfg;
}

static atomic_uint write_count, write_failures;
uint32_t settings_write_count(void) { return write_count; }
uint32_t settings_write_failures(void) { return write_failures; }

bool settings_write_blob(const char *key, const void *data, size_t length)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, key, data, length);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    ++write_count;
    if (err != ESP_OK) {
        ++write_failures;
        ESP_LOGE(TAG, "save %s failed: %s", key, esp_err_to_name(err));
    }
    return err == ESP_OK;
}

static cooling_t cooling;
const cooling_t *cooling_get(void) { return &cooling; }

bool cooling_valid(const cooling_t *c)
{
    if (c->version != COOL_VERSION || c->mode > COOL_CURVE || c->source > 3 || !c->fixed || c->fixed > 100)
        return false;
    for (int i = 0; i < COOL_POINTS; i++) {
        if (c->temp[i] != (i + 1) * 10 || !c->speed[i] || c->speed[i] > 100) return false;
    }
    return true;
}

// v1 and v2 used adjustable temperatures. Sample the old line at each new fixed temperature.
static bool migrate_curve(size_t size)
{
    int n = cooling.version == 1 ? 5 : cooling.version == 2 ? 9 : 0;
    if (!n || size != offsetof(cooling_t, temp) + 2 * n) return false;
    uint8_t old[18];
    memcpy(old, (const uint8_t *)&cooling + offsetof(cooling_t, temp), 2 * n);
    const uint8_t *speed = old + n;
    for (int i = 0; i < n; i++) {
        if (old[i] > 100 || (i && old[i] <= old[i-1]) || !speed[i] || speed[i] > 100) return false;
    }
    cooling.version = COOL_VERSION;
    for (int i = 0; i < COOL_POINTS; i++) {
        int t = cooling.temp[i] = 10 * (i + 1);
        int k = 0;
        while (k < n && old[k] < t) ++k;
        if (!k || k == n) cooling.speed[i] = speed[k ? n-1 : 0];
        else {
            int span = old[k] - old[k-1];
            cooling.speed[i] = (speed[k-1] * (old[k] - t) + speed[k] * (t - old[k-1]) + span - 1) / span;
        }
    }
    return cooling_valid(&cooling);
}

static void cooling_load(void)
{
    nvs_handle_t h;
    size_t size = sizeof cooling;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        esp_err_t result = nvs_get_blob(h, "cooling", &cooling, &size);
        nvs_close(h);
        if (result == ESP_OK && size == sizeof cooling && cooling_valid(&cooling)) return;
        if (result == ESP_OK && migrate_curve(size)) return;
    }
    cooling = (cooling_t){.version = COOL_VERSION, .fixed = 60,
                          .temp = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100},
                          .speed = {35, 35, 35, 45, 60, 80, 100, 100, 100, 100}};
}

bool cooling_save(const cooling_t *c)
{
    if (!cooling_valid(c)) return false;
    if (memcmp(&cooling, c, sizeof cooling) && !settings_write_blob("cooling", c, sizeof cooling)) return false;
    cooling = *c;
    return true;
}

bool settings_save(void)
{
    return settings_write_blob(NVS_KEY, &s_cfg, sizeof s_cfg);
}

// At boot no writers are running. A live reset requires maintenance mode and the settings lock.
bool settings_factory_reset(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_erase_all(h) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

calibration_t *settings_get_cal(void)
{
    return &s_cal;
}

bool settings_save_cal(void)
{
    return settings_write_blob("cal", &s_cal, sizeof s_cal);
}

bool settings_try_lock(void)
{
    return s_mutex && xSemaphoreTake(s_mutex, 0) == pdTRUE;
}

bool settings_lock(void)
{
    if (!s_mutex) {
        return false;
    }
    return xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) == pdTRUE;
}

void settings_unlock(void)
{
    if (s_mutex) {
        xSemaphoreGive(s_mutex);
    }
}

static deck_settings_t s_deck;
static portMUX_TYPE s_deck_mux = portMUX_INITIALIZER_UNLOCKED;

_Static_assert(offsetof(deck_settings_t, saver_s) == 28 && offsetof(deck_settings_t, temp3_offset) == 20,
               "deck NVS layout");

_Static_assert(sizeof(deck_settings_t) == 48 && offsetof(deck_settings_t, saver_on_s) == 44 && offsetof(deck_settings_t, oled_color) == 40 && offsetof(deck_settings_t, boot_mode) == 36,
               "preserve the first 36 bytes for migration");

uint8_t power_memory_read(void)
{
    uint8_t state = MEMORY_LOCK;
    size_t size = sizeof state;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return MEMORY_LOCK;
    esp_err_t err = nvs_get_blob(h, "output", &state, &size);
    nvs_close(h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return MEMORY_OFF;
    return err == ESP_OK && size == 1 && state <= MEMORY_OC_LV ? state : MEMORY_LOCK;
}

bool power_memory_save(uint8_t state)
{
    return state <= MEMORY_OC_LV && settings_write_blob("output", &state, sizeof state);
}
enum { RADIO_TAG = 0xA7 };
bool radio_power_valid(int dbm)
{
    return dbm == 5 || dbm == 11 || dbm == 14 || dbm == 18 || dbm == 20;
}

bool deck_valid(const deck_settings_t *v)
{
    return v->oled_fast <= 1 && v->web_slow <= 1 && v->web_direct <= 1 &&
           v->oled_color <= 2 && v->boot_mode <= POWER_RESTORE && v->fast_boot <= 1 && v->ac_recover <= 1 &&
           v->ac_delay <= 60 && v->radio_tag == RADIO_TAG &&
           radio_power_valid(v->tx_dbm) && v->standby_eco <= 1 &&
           v->max_minutes <= 10080 && saver_standby(v->saver_mode) < SAVER_COUNT &&
           saver_running(v->saver_mode) < SAVER_COUNT &&
           (v->saver_on_s == 0 || (v->saver_on_s >= 10 && v->saver_on_s <= 3600)) &&
           (v->saver_s == 0 || (v->saver_s >= 10 && v->saver_s <= 3600)) &&
           (v->suffix_len == 0 || v->suffix_len == 3 || v->suffix_len == 4 || v->suffix_len == 6 ||
            v->suffix_len == 12) &&
           v->version == DECK_VERSION && v->triple_click < KEY_COUNT && v->style < STYLE_COUNT &&
           v->start_page < PAGE_COUNT && v->click < KEY_COUNT && v->double_click < KEY_COUNT &&
           v->hold_ms >= 1500 && v->hold_ms <= 5000 &&
           (v->cycle_s == 0 || (v->cycle_s >= 5 && v->cycle_s <= 120)) &&
           (v->dim_s == 0 || (v->dim_s >= 10 && v->dim_s <= 3600)) && v->scroll_speed >= 8 &&
           v->scroll_speed <= 60 && v->rated_w <= 10000 && v->address >= 0x58 && v->address <= 0x5F &&
           v->profile < PROFILE_COUNT && v->extended <= 1 && v->self_test <= 1 && v->temp3_offset >= -100 &&
           v->temp3_offset <= 100 && v->linear_offset >= -10 && v->linear_offset <= 10;
}

static uint8_t default_suffix(void)
{
    return (!strcmp(s_cfg.ap_ssid, "Dell-PowerDeck") || !strcmp(s_cfg.ap_ssid, "D495E-S1")) ? 4 : 0;
}

void deck_load(bool legacy)
{
    nvs_handle_t h;
    size_t sz = sizeof(s_deck);
    bool missing = false;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        esp_err_t err = nvs_get_blob(h, "deck", &s_deck, &sz);
        missing = err == ESP_ERR_NVS_NOT_FOUND;
        nvs_close(h);
        if (err == ESP_OK && (sz == sizeof(s_deck) || sz == 44 || sz == 40 || sz == 36 || (sz == 28 && s_deck.version == 1))) {
            bool upgrade = s_deck.version == 1;
            bool migrate = s_deck.version >= 1 && s_deck.version < DECK_VERSION;
            if (s_deck.version < 4 || sz < 44)
                s_deck.oled_fast = s_deck.web_slow = s_deck.web_direct = 0;
            // The full-size v2 record cannot distinguish an explicit choice from
            // an inherited self-test flag. Require a fresh opt-in for that layout.
            if (sz >= 44 && s_deck.version == 2) s_deck.self_test = 0;
            if (migrate) s_deck.version = DECK_VERSION;
            if (sz <= 40) s_deck.oled_color = 0;
            if (sz <= 36) {
                s_deck.boot_mode = s_cfg.auto_power_on ? POWER_START : POWER_STANDBY;
                s_deck.ac_delay = 10;
                s_deck.ac_recover = 1;
                s_deck.fast_boot = 0;
            }
            if (upgrade) {
                s_deck.saver_s = 300;
                s_deck.saver_mode = 1;
                s_deck.max_minutes = 0;
                if (s_deck.click == KEY_NEXT && s_deck.double_click == KEY_STYLE)
                    s_deck.double_click = KEY_PREV;
                s_deck.triple_click = KEY_STYLE;
                s_deck.suffix_len = default_suffix();
            }
            if (migrate || sz < sizeof s_deck) {
                s_deck.saver_on_s = s_deck.saver_s;
                // Only replace the previous factory pair, preserve other customized modes.
                if (s_deck.saver_mode == SAVER_MIX && s_deck.saver_s == 60) {
                    s_deck.saver_mode = SAVER_MIX | (SAVER_MIX << 4);
                    s_deck.saver_s = 30;
                }
            }
            if (upgrade || s_deck.radio_tag != RADIO_TAG || !radio_power_valid(s_deck.tx_dbm) ||
                s_deck.standby_eco > 1) {
                s_deck.radio_tag = RADIO_TAG;
                s_deck.tx_dbm = 20;
                s_deck.standby_eco = 1;
            }
            if (deck_valid(&s_deck)) {
                if ((migrate || sz < sizeof s_deck) && !deck_save(&s_deck)) ESP_LOGE(TAG, "Could not persist key migration");
                return;
            }
        }
    }
    deck_settings_t initial = {
        .version = DECK_VERSION,
        .boot_mode = missing && legacy && s_cfg.auto_power_on ? POWER_START : POWER_STANDBY,
        // Only new settings opt in. Corrupt/unreadable settings must fail closed.
        .ac_recover = missing,
        .ac_delay = 10,
        .radio_tag = RADIO_TAG,
        .tx_dbm = 20,
        .standby_eco = 1,
        .click = KEY_NEXT,
        .double_click = KEY_PREV,
        .triple_click = KEY_STYLE,
        .suffix_len = default_suffix(),
        .scroll_speed = 24,
        .hold_ms = 2000,
        .dim_s = 30,
        .saver_s = 30,
        .saver_on_s = 60,
        .saver_mode = SAVER_MIX | (SAVER_MIX << 4),
        .self_test = 0,
        .address = 0x58,
        .profile = legacy ? PROFILE_D495 : PROFILE_AUTO,
    };
    s_deck = initial;
    if (!deck_save(&initial)) ESP_LOGE(TAG, "Could not persist PowerDeck defaults");
}

deck_settings_t deck_get(void)
{
    taskENTER_CRITICAL(&s_deck_mux);
    deck_settings_t copy = s_deck;
    taskEXIT_CRITICAL(&s_deck_mux);
    return copy;
}

// Callers serialize edit / commit with settings_lock(). Never hold a spinlock over NVS.
bool deck_save(const deck_settings_t *next)
{
    if (!deck_valid(next)) return false;
    if (!settings_write_blob("deck", next, sizeof(*next))) return false;
    taskENTER_CRITICAL(&s_deck_mux);
    s_deck = *next;
    taskEXIT_CRITICAL(&s_deck_mux);
    return true;
}

static page_order_t pages;
static bool valid_pages(page_order_t order)
{
    unsigned mask = 0;
    for (int i = 0; i < PAGE_COUNT; ++i) {
        if (order.ids[i] >= PAGE_COUNT) return false;
        mask |= 1u << order.ids[i];
    }
    return mask == (1u << PAGE_COUNT) - 1;
}
static void page_order_load(void)
{
    nvs_handle_t h;
    size_t n = sizeof pages;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        esp_err_t result = nvs_get_blob(h, "pages", &pages, &n);
        nvs_close(h);
        if (result == ESP_OK && n == sizeof pages && valid_pages(pages)) return;
        // An existing custom order keeps all its positions, including the home page.
        if (result == ESP_OK && n == PAGE_SESSION) {
            pages.ids[PAGE_SESSION] = PAGE_SESSION;
            if (valid_pages(pages)) return;
        }
    }
    pages = (page_order_t){.ids = DEFAULT_PAGE_ORDER};
}
page_order_t page_order_get(void)
{
    taskENTER_CRITICAL(&s_deck_mux);
    page_order_t copy = pages;
    taskEXIT_CRITICAL(&s_deck_mux);
    return copy;
}
bool page_order_save(page_order_t order)
{
    if (!valid_pages(order) || !settings_write_blob("pages", &order, sizeof order)) return false;
    taskENTER_CRITICAL(&s_deck_mux);
    pages = order;
    taskEXIT_CRITICAL(&s_deck_mux);
    return true;
}
