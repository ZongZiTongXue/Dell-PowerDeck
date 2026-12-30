// Exercise the firmware's NVS loader against the original d495e keys and byte layout.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#undef NDEBUG
#include <assert.h>
#include "settings.h"
#include "wifi_candidates.h"
#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND (-1)
#define ESP_LOGE(...)
#define ESP_LOGI(...)
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(p) (void)(p)
#define taskEXIT_CRITICAL(p) (void)(p)
#define pdMS_TO_TICKS(t) t
#define xSemaphoreCreateMutex() 1
#define xSemaphoreTake(m, t) 1
#define xSemaphoreGive(m) (void)m
#define pdTRUE 1
#define NVS_READONLY 0
#define NVS_READWRITE 1
#define nvs_commit(h) 0
#define nvs_close(h) (void)h
#define strlcpy(d, s, n) snprintf(d, n, "%s", s)
typedef int esp_err_t, nvs_handle_t, SemaphoreHandle_t;
static struct {
    size_t size;
    uint8_t buf[4096];
} mem[8];
static bool fail_write;
static int key_index(const char *name)
{
    if (!strcmp(name, "actions1")) return 6;
    if (!strcmp(name, "faults1")) return 7;
    if (!strcmp(name, "output")) return 5;
    if (!strcmp(name, "cooling")) return 4;
    if (!strcmp(name, "cfg")) return 0;
    if (!strcmp(name, "cal")) return 1;
    if (!strcmp(name, "pages")) return 3;
    assert(!strcmp(name, "deck"));
    return 2;
}
static int nvs_open(const char *name, int mode, int *h)
{
    assert(!strcmp(name, "d495e"));
    *h = 1;
    return 0;
}
static int nvs_get_blob(int h, const char *name, void *d, size_t *sz)
{
    int k = key_index(name);
    if (!mem[k].size || *sz < mem[k].size) return -1;
    *sz = mem[k].size;
    memcpy(d, mem[k].buf, *sz);
    return 0;
}
static int nvs_set_blob(int h, const char *name, const void *d, size_t sz)
{
    int k = key_index(name);
    if (fail_write) return -1;
    assert(sz <= sizeof mem[k].buf);
    mem[k].size = sz;
    memcpy(mem[k].buf, d, sz);
    return 0;
}
static int nvs_erase_all(int h)
{
    if (fail_write) return -1;
    memset(mem, 0, sizeof mem);
    return 0;
}
#include "settings.c"
#include "events.c"
static bool synced;
bool wifi_mgr_clock_ready(void) { return synced; }
int main(void)
{
    char uuid[33], ssid[33];
    const char mac[] = "B48284A120EA";
    assert(!panel_id(uuid, "???", mac) && !strcmp(uuid, "Dell-PowerDeck_20EA"));
    assert(panel_id(uuid, " D750E-S1  ", mac) && !strcmp(uuid, "D750E-S1_20EA"));
    panel_ssid(ssid, "Dell-PowerDeck", 4, uuid, mac);
    assert(!strcmp(uuid, ssid));
    panel_ssid(ssid, "Lab", 3, uuid, mac);
    assert(!strcmp(ssid, "Lab_0EA"));
    panel_ssid(ssid, "MyLab_0123", 0, uuid, mac);
    assert(!strcmp(ssid, "MyLab_0123") && !strcmp(uuid, "D750E-S1_20EA"));
    panel_ssid(ssid, "", 0, uuid, mac);
    assert(!strcmp(uuid, ssid));
    assert(panel_id(uuid, "D1100E-S0-REV0123456789012345678901", mac) && strlen(uuid) == 32);
    puts("PASS model UUID, USB fallback, legacy and custom SSIDs, reset and length");
    events_init();
    pmbus_data_t status = {.online = true, .status_valid = true, .status_word = 0x200c};
    status.status[ST_TEMP] = 0x80;
    status.status[ST_INPUT] = 0x10;
    alarm_cursor_t cursor = {0};
    status.val[POUT] = 523.6f;
    status.sampled_ms = 100;
    events_alarm(0, &status, false, 100, &cursor);
    status.sampled_ms = 600;
    status.val[POUT] = 0;
    status.val[IOUT] = NAN;
    status.val[TEMP1] = 81.2f;
    status.rating = 495;
    assert(events_alarm(0x10003, &status, false, 610, &cursor));
    assert(cursor.count == 3 && cursor.code == 0x10003);
    assert(!events_alarm(0x10003, &status, false, 3609, &cursor) && cursor.index == 0);
    events_alarm(0x10003, &status, false, 3610, &cursor);
    assert(cursor.index == 1 && !strcmp(alarm_info(cursor.code).id, "P102"));
    events_alarm(0x10003, &status, false, 6610, &cursor);
    assert(cursor.index == 2 && !strcmp(alarm_info(cursor.code).id, "P201"));
    events_alarm(0x10003, &status, false, 9610, &cursor);
    assert(!cursor.index && cursor.code == 0x10003);
    event_list_t log;
    events_read(true, &log);
    assert(log.count == 3 && !log.rows[0].utc);
    assert(log.samples[0].peak_dw == 5236 && log.samples[0].peak_age_ms == 510 && !log.samples[0].pout_dw);
    assert(log.samples[2].temp_dc[0] == 812 && log.samples[1].iout_ca == UINT16_MAX);
    events_alarm(0, NULL, false, 9700, &cursor);
    synced = true;
    events_alarm(0x10003, NULL, false, 9800, &cursor);
    for (unsigned i = 0; i < 54; i++) events_add((event_t){.kind = EV_FAN, .id = i});
    events_flush(100);
    memset(lists, 0, sizeof lists);
    events_init();
    events_read(true, &log);
    assert(log.count == 4 && log.rows[0].utc >= 1704067200);
    assert(log.samples[1].peak_dw == 5236 && !log.samples[0].online && log.samples[0].peak_dw == UINT32_MAX);
    assert(mem[6].size == 1204);
    mem[7].size = 1204;
    events_init();
    events_read(true, &log);
    assert(log.count == 4 && !log.samples[1].present);
    events_read(false, &log);
    assert(log.count == 50 && log.rows[49].id == 4 && log.rows[0].id == 53);
    events_clear(true);
    fail_write = true;
    uint32_t attempts = settings_write_count(), failures = settings_write_failures();
    events_flush(200);
    for (unsigned t = 230; t < 30200; t += 30) events_flush(t);
    assert(settings_write_count() == attempts + 1 && settings_write_failures() == failures + 1);
    fail_write = false;
    events_flush(30200);
    assert(settings_write_count() == attempts + 2 && settings_write_failures() == failures + 1);
    events_init();
    events_read(true, &log);
    assert(!log.count);
    events_read(false, &log);
    assert(log.count == 50);
    mem[6].size = 484;
    mem[6].buf[480] = 20;
    events_init();
    events_read(false, &log);
    assert(log.count == 20 && log.rows[19].id == 34);
    events_add((event_t){.kind = EV_CONDITION});
    events_add((event_t){.kind = EV_FAN});
    event_t n;
    assert(events_take(&n) && event_sticky(&n) && !events_take(&n));
    events_add((event_t){.kind = EV_WIFI_FAILED, .id = 202, .metric = 2});
    events_read(true, &log);
    assert(log.rows[0].kind == EV_WIFI_FAILED && !events_take(&n));
    char title[32], detail[96];
    event_text(log.rows, title, detail);
    assert(strstr(detail, "#2") && strstr(detail, "密码") && strstr(detail, "202"));
    events_clear(true);
    status.status_word = 0x4000;
    status.status[ST_IOUT] = 0x23;
    uint32_t overload = alarm_code(&status, 0, false);
    assert(events_alarm(overload, &status, false, 32000, &cursor) && cursor.count == 1);
    assert(!events_alarm(overload, &status, false, 33000, &cursor));
    events_flush(34000);
    events_init();
    events_read(true, &log);
    assert(log.count == 1 && !strcmp(alarm_info(log.rows[0].id).id, "P402"));
    alarm_hint(detail, log.rows[0].id, log.rows[0].metric);
    assert(strstr(detail, "P404") && strstr(detail, "P405"));
    puts("PASS event persistence, unsynced clock, deduplication, rollover, shutdown priority");
    settings_init();
    assert(!deck_get().boot_mode && !deck_get().fast_boot && deck_get().ac_recover && deck_get().ac_delay == 10);
    assert(power_memory_read() == MEMORY_OFF && power_memory_save(MEMORY_ON));
    settings_init();
    assert(power_memory_read() == MEMORY_ON);
    assert(cooling_get()->mode == COOL_AUTO);
    uint8_t legacy[] = {1, COOL_AUTO, 2, 60, 30, 40, 50, 60, 70, 35, 45, 60, 80, 100};
    nvs_set_blob(1, "cooling", legacy, sizeof legacy);
    settings_init();
    cooling_t curve = *cooling_get();
    assert(curve.version == COOL_VERSION && curve.source == 2 && curve.temp[4] == 50 && curve.speed[8] == 100);
    uint8_t v2[] = {2, COOL_CURVE, 1, 72, 20, 30, 35, 40, 50, 55, 60, 70, 85, 35, 35, 40, 45, 60, 70, 80, 100, 100};
    nvs_set_blob(1, "cooling", v2, sizeof v2);
    settings_init();
    curve = *cooling_get();
    assert(curve.mode == COOL_CURVE && curve.fixed == 72 && curve.source == 1);
    for (int i = 0; i < COOL_POINTS; ++i) assert(curve.temp[i] == 10 * (i+1));
    assert(curve.speed[0] == 35 && curve.speed[3] == 45 && curve.speed[9] == 100);
    assert(cooling_save(&curve));
    settings_init();
    assert(cooling_get()->mode == COOL_CURVE);
    curve.temp[2] = curve.temp[1];
    assert(!cooling_save(&curve));
    curve = *cooling_get();
    curve.speed[2] = curve.speed[4] = 100;
    curve.speed[3] = 1;
    assert(cooling_save(&curve));
    settings_init();
    assert(cooling_get()->speed[3] == 1);
    curve.speed[3] = 0;
    assert(!cooling_save(&curve));
    curve = *cooling_get();
    curve.fixed = 101;
    assert(!cooling_save(&curve));
    mem[4].buf[0] = 0xff;
    settings_init();
    assert(cooling_get()->mode == COOL_AUTO);
    assert(deck_get().profile == PROFILE_AUTO && !deck_get().self_test);
    assert(!settings_get()->ap_ssid[0] && settings_get()->brightness == 80);
    const cond_task_t *boost = settings_get()->cond_tasks;
    assert(settings_get()->cond_count == 1 && boost->enabled && boost->domain == CDOM_THERMAL &&
           boost->quantity == CTHERM_CHIP && boost->threshold == 55 && boost->compare == CCMP_GT &&
           duration_seconds(boost) == 10 && boost->action == CACTION_FAN && boost->fan_percent == 50);
    assert(deck_get().saver_mode == (SAVER_MIX | (SAVER_MIX << 4)) && deck_get().saver_s == 30 &&
           deck_get().saver_on_s == 60 && deck_get().dim_s == 30);
    assert(!deck_get().cycle_s && deck_get().boot_mode == POWER_STANDBY);
    assert(settings_get()->ap_enabled && settings_get()->wifi_enabled && !settings_get()->keep_ap);
    assert(deck_get().tx_dbm == 20 && deck_get().standby_eco);
    deck_settings_t radio = deck_get();
    radio.version = 4;
    radio.saver_mode = SAVER_MIX;
    radio.saver_s = 60;
    radio.web_slow = radio.oled_fast = 1;
    nvs_set_blob(1, "deck", &radio, 44);
    settings_init();
    assert(deck_get().saver_s == 30 && deck_get().saver_on_s == 60 && deck_get().oled_fast &&
           deck_get().web_slow && saver_running(deck_get().saver_mode) == SAVER_MIX);
    radio.saver_s = 120;
    radio.saver_mode = SAVER_BLANK | (SAVER_FACE << 4);
    nvs_set_blob(1, "deck", &radio, 44);
    settings_init();
    assert(deck_get().saver_s == 120 && deck_get().saver_on_s == 120 && deck_get().saver_mode == radio.saver_mode);
    radio = deck_get();
    radio.saver_on_s = 9;
    assert(!deck_save(&radio));
    radio.saver_on_s = 3601;
    assert(!deck_save(&radio));
    radio.saver_on_s = 0;
    assert(deck_save(&radio));
    settings_init();
    assert(!deck_get().saver_on_s && deck_get().saver_s == 120);
    radio.version = 3;
    radio.oled_fast = radio.web_slow = radio.web_direct = 0xff;
    nvs_set_blob(1, "deck", &radio, 44);
    settings_init();
    radio = deck_get();
    assert(radio.version == DECK_VERSION && !radio.oled_fast && !radio.web_slow && !radio.web_direct);
    radio.oled_fast = radio.web_slow = radio.web_direct = 1;
    assert(deck_save(&radio));
    settings_init();
    assert(deck_get().oled_fast && deck_get().web_slow && deck_get().web_direct);
    radio.web_slow = 2;
    assert(!deck_save(&radio));
    // A full-size v2 record must not power the load, even if NVS is read-only.
    radio.version = 2;
    radio.self_test = 1;
    radio.oled_color = 2;
    assert(sizeof radio == 48);
    nvs_set_blob(1, "deck", &radio, 44);
    fail_write = true;
    settings_init();
    assert(!deck_get().self_test);
    fail_write = false;
    settings_init();
    radio = deck_get();
    assert(radio.version == DECK_VERSION && !radio.self_test && radio.oled_color == 2);
    radio.self_test = 1; // A subsequent explicit choice survives reboot.
    assert(deck_save(&radio));
    settings_init();
    assert(deck_get().oled_color == 2 && deck_get().self_test);
    radio.oled_color = 3;
    assert(!deck_save(&radio));
    radio.version = 2;
    nvs_set_blob(1, "deck", &radio, 40);
    settings_init();
    assert(deck_get().self_test && deck_get().version == DECK_VERSION);
    radio.self_test = 0;
    nvs_set_blob(1, "deck", &radio, 40);
    settings_init();
    radio = deck_get();
    assert(!radio.oled_color && !radio.self_test);
    radio.style = STYLE_METER;
    memset(&radio.radio_tag, 0xff, 3); // arbitrary pre-v2.3 padding must not invalidate user settings
    nvs_set_blob(1, "deck", &radio, sizeof radio);
    settings_init();
    radio = deck_get();
    assert(radio.style == STYLE_METER && radio.tx_dbm == 20 && radio.standby_eco);
    radio.tx_dbm = 9;
    assert(!deck_save(&radio));
    radio.tx_dbm = 14;
    radio.standby_eco = 0;
    assert(deck_save(&radio));
    settings_get()->ap_enabled = settings_get()->wifi_enabled = false;
    assert(settings_save());
    settings_init();
    assert(!settings_get()->ap_enabled && !settings_get()->wifi_enabled);
    assert(deck_get().tx_dbm == 14 && !deck_get().standby_eco);
    page_order_t pages = page_order_get();
    assert(pages.ids[1] == PAGE_OUTPUT);
    pages.ids[1] = PAGE_INPUT;
    assert(!page_order_save(pages));
    pages.ids[2] = PAGE_OUTPUT;
    assert(page_order_save(pages));
    settings_init();
    assert(page_order_get().ids[1] == PAGE_INPUT);
    uint8_t previous_order[] = {0, 6, 7, 10, 2, 1, 3, 5, 4, 8, 9};
    nvs_set_blob(1, "pages", previous_order, sizeof previous_order);
    settings_init();
    pages = page_order_get();
    assert(!memcmp(pages.ids, previous_order, sizeof previous_order) && pages.ids[11] == PAGE_SESSION);
    memset(mem, 0, sizeof mem);
    app_settings_t old = {.magic = 0x44343935,
                          .version = 2,
                          .period_count = 1,
                          .cond_count = 1,
                          .next_task_id = 3,
                          .ap_enabled = true,
                          .ap_ssid = "D495E-S1",
                          .brightness = 69,
                          .auto_power_on = true};
    old.period_tasks[0].id = 1;
    ((uint8_t *)&old.cond_tasks[0])[14] = 1;
    old.cond_tasks[0].duration = 3;
    assert(old.cond_tasks[0].enabled && duration_seconds(&old.cond_tasks[0]) == 180);
    old.cond_tasks[0].threshold = 124.75f;
    calibration_t cal = {.vout = .391f, .iin = .11f};
    nvs_set_blob(1, "cfg", &old, offsetof(app_settings_t, additional));
    nvs_set_blob(1, "cal", &cal, sizeof cal);
    settings_init();
    assert(deck_get().profile == PROFILE_D495 && !deck_get().self_test);
    old.version = SETTINGS_VERSION;
    assert(!memcmp(&old, settings_get(), sizeof old) && !memcmp(&cal, settings_get_cal(), sizeof cal));
    app_settings_t v3 = old;
    v3.version = 3;
    v3.keep_ap = true;
    v3.router = (saved_wifi_t){"Studio", "test-pass"};
    nvs_set_blob(1, "cfg", &v3, offsetof(app_settings_t, additional));
    settings_init();
    app_settings_t *cfg = settings_get();
    assert(cfg->keep_ap && !strcmp(cfg->router.pass, "test-pass"));
    assert(router_update(cfg, "Guest", NULL, false) && !*router_at(cfg, 1)->pass);
    assert(router_update(cfg, "Studio", NULL, false) && !strcmp(cfg->router.pass, "test-pass"));
    assert(router_update(cfg, "Guest", "changed!", false));
    assert(router_update(cfg, "A", NULL, false) && router_update(cfg, "B", NULL, false));
    assert(router_update(cfg, "C", NULL, false) && !router_update(cfg, "D", NULL, false));
    assert(router_update(cfg, "Studio", NULL, true) && settings_save());
    settings_init();
    assert(!strcmp(cfg->router.pass, "changed!") && !strcmp(cfg->router.ssid, "Guest"));
    assert(!*router_at(cfg, 4)->ssid && !*router_at(cfg, 4)->pass);
    puts("PASS v3 Wi-Fi migration, update, capacity, forget and reload");
    app_settings_t boot = {.wifi_enabled = true, .ap_enabled = true};
    wifi_plan_t plan = wifi_boot_plan(&boot, false);
    assert(plan.hotspot && !plan.station && !plan.fallback);
    assert(router_update(&boot, "Home", "savedpass", false));
    plan = wifi_boot_plan(&boot, false);
    assert(!plan.hotspot && plan.station && plan.fallback);
    plan = wifi_boot_plan(&boot, true);
    assert(plan.hotspot && !plan.station && !plan.fallback);
    boot.keep_ap = true;
    plan = wifi_boot_plan(&boot, false);
    assert(plan.station && plan.hotspot && !plan.fallback);
    boot.ap_enabled = false;
    plan = wifi_boot_plan(&boot, false);
    assert(plan.station && !plan.hotspot && !plan.fallback);
    boot.wifi_enabled = false;
    plan = wifi_boot_plan(&boot, false);
    assert(!plan.station && !plan.hotspot && !plan.fallback);
    puts("PASS STA-first boot, temporary AP, no credentials, AP+STA, STA-only and offline");
    const saved_wifi_t nets[SAVED_WIFI_MAX] = {{"Slow", ""}, {"Home", "same-pass"}, {"Hidden", ""}, {"Office", "test-pass"}};
    wifi_candidates_t candidates = {0};
    candidate_seen(&candidates, nets, "Other", -3, false);
    candidate_seen(&candidates, nets, "Home", -61, true);
    candidate_seen(&candidates, nets, "Slow", -83, false);
    candidate_seen(&candidates, nets, "Office", -35, true);
    candidate_seen(&candidates, nets, "Home", -23, false); // Do not rank open namesakes.
    candidate_seen(&candidates, nets, "Office", -80, true);
    assert(candidate_next(&candidates, nets) == 3);
    assert(candidate_next(&candidates, nets) == 1);
    assert(candidate_next(&candidates, nets) == 0);
    assert(candidate_next(&candidates, nets) == 2);
    assert(candidate_next(&candidates, nets) == -1);
    puts("PASS strongest saved Wi-Fi, duplicates, auth mismatch, retry order and hidden fallback");
    deck_settings_t d = deck_get();
    assert(d.version == DECK_VERSION && d.double_click == KEY_PREV && d.triple_click == KEY_STYLE && d.suffix_len == 4);
    assert(d.boot_mode == POWER_START);
    nvs_set_blob(1, "deck", &d, 36);
    settings_init();
    assert(deck_get().boot_mode == POWER_START && deck_get().ac_recover && deck_get().ac_delay == 10);
    d.ac_recover = 0;
    d.ac_delay = 5;
    assert(deck_save(&d));
    settings_init();
    assert(!deck_get().ac_recover && deck_get().ac_delay == 5);
    d.boot_mode = POWER_RESTORE;
    d.fast_boot = d.ac_recover = 1;
    d.ac_delay = 61;
    assert(!deck_save(&d));
    d.ac_delay = 0;
    assert(deck_save(&d));
    settings_init();
    assert(deck_get().boot_mode == POWER_RESTORE && deck_get().ac_recover && deck_get().fast_boot && !deck_get().ac_delay);
    mem[2].buf[36] = 0xff;
    settings_init();
    assert(deck_get().boot_mode == POWER_STANDBY && !deck_get().ac_recover);
    d.version = 1;
    d.double_click = KEY_STYLE;
    d.triple_click = d.suffix_len = 0xff;
    d.self_test = 1;
    d.temp3_offset = 1.25f;
    nvs_set_blob(1, "deck", &d, 28);
    settings_init();
    d = deck_get();
    assert(d.saver_s == 300 && d.saver_mode == 1 && !d.max_minutes && d.double_click == KEY_PREV &&
           d.triple_click == KEY_STYLE && d.self_test && d.temp3_offset == 1.25f && d.suffix_len == 4);
    d.version = 1;
    d.double_click = KEY_HOME;
    nvs_set_blob(1, "deck", &d, 28);
    settings_init();
    d = deck_get();
    assert(d.double_click == KEY_HOME);
    d.style = STYLE_WINDOW;
    d.address = 0x5F;
    d.profile = PROFILE_LINEAR;
    assert(deck_save(&d));
    settings_init();
    assert(deck_get().style == STYLE_WINDOW && deck_get().address == 0x5F);
    deck_settings_t idle_settings = d;
    idle_settings.saver_mode = SAVER_ROAM | (SAVER_BLANK << 4);
    assert(deck_save(&idle_settings));
    settings_init();
    assert(deck_get().saver_mode == idle_settings.saver_mode);
    idle_settings.saver_mode = 0x08;
    assert(!deck_save(&idle_settings));
    idle_settings.saver_mode = 0x80;
    assert(!deck_save(&idle_settings));
    assert(deck_save(&d));
    d.hold_ms = 100;
    assert(!deck_save(&d));
    d.hold_ms = 2000;
    d.address = 0x3C;
    assert(!deck_save(&d));
    fail_write = true;
    d.address = 0x58;
    assert(!deck_save(&d));
    assert(deck_get().address == 0x5F);
    assert(!settings_factory_reset());
    fail_write = false;
    assert(settings_factory_reset());
    settings_init();
    assert(!settings_get()->period_count && !settings_get()->auto_power_on && !deck_get().self_test &&
           settings_get_cal()->vout == .383f);
    puts("PASS NVS defaults, legacy settings, tasks, offsets, reboot, bounds and failed write");
}
