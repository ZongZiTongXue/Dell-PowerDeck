#include "web.h"
#include "events.h"
#include "esp_random.h"
#include "access.h"
#include "portal.h"
#include "lwip/sockets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_app_desc.h"
#include "ui.h"
#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_pm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "pmbus.h"
#include "psu_ctrl.h"
#include "sched.h"
#include "settings.h"
#include "trend.h"
#include "wifi_mgr.h"

static const char *TAG = "web";
static httpd_handle_t s_server;

extern const char login_start[] asm("_binary_login_html_start");
extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

/* ---------------- helpers ---------------- */

static esp_err_t send_json(httpd_req_t *req, cJSON *root)
{
    if (!root) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "oom");
    }
    char *txt = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!txt) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "oom");
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_sendstr(req, txt);
    cJSON_free(txt);
    return err;
}

static esp_err_t send_ok(httpd_req_t *req)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", true);
    return send_json(req, r);
}

static esp_err_t send_err(httpd_req_t *req, const char *msg)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", false);
    cJSON_AddStringToObject(r, "error", msg);
    httpd_resp_set_status(req, "400 Bad Request");
    return send_json(req, r);
}

static int read_body(httpd_req_t *req, char *buf, size_t size)
{
    if (req->content_len == 0 || req->content_len >= size) {
        return -1;
    }
    int timeouts = 0;
    size_t got = 0;
    while (got < req->content_len) {
        int r = httpd_req_recv(req, buf + got, req->content_len - got);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) {
                continue;
            }
            return -1;
        }
        got += (size_t)r;
    }
    buf[got] = '\0';
    return (int)got;
}

static int jint(cJSON *o, const char *k, int def)
{
    cJSON *v = cJSON_GetObjectItem(o, k);
    if (cJSON_IsNumber(v) && isfinite(v->valuedouble)) return v->valueint;
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v) ? 1 : 0;
    return def;
}

static double jnum(cJSON *o, const char *k, double def)
{
    cJSON *v = cJSON_GetObjectItem(o, k);
    return cJSON_IsNumber(v) ? v->valuedouble : def;
}

static bool jbool(cJSON *o, const char *k, bool def)
{
    cJSON *v = cJSON_GetObjectItem(o, k);
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v);
    if (cJSON_IsNumber(v)) return v->valuedouble != 0;
    return def;
}

static const char *jstr(cJSON *o, const char *k, const char *def)
{
    cJSON *v = cJSON_GetObjectItem(o, k);
    return cJSON_IsString(v) ? v->valuestring : def;
}

/* ---------------- static page ---------------- */

extern const char css_start[] asm("_binary_style_css_start");
extern const char js_start[] asm("_binary_app_js_start");
extern const char samples_start[] asm("_binary_samples_js_start");

extern const char saver_start[] asm("_binary_saver_js_start");
static esp_err_t api_asset(httpd_req_t *req)
{
    bool css = !strcmp(req->uri, "/style.css");
    const char *data = css ? css_start : !strcmp(req->uri, "/app.js") ? js_start :
                       !strcmp(req->uri, "/saver.js") ? saver_start : samples_start;
    httpd_resp_set_type(req, css ? "text/css; charset=utf-8" : "text/javascript; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, data);
}

static esp_err_t api_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    if (!access_allowed(req)) return httpd_resp_sendstr(req, login_start);
    return httpd_resp_send(req, index_html_start, (ssize_t)(index_html_end - index_html_start - 1));
}

/* ---------------- status ---------------- */

static void add_sample(cJSON *r, const char *name, double v)
{
    if (isfinite(v))
        cJSON_AddNumberToObject(r, name, round(v * 10000.0) / 10000.0);
    else
        cJSON_AddNullToObject(r, name);
}

static esp_err_t api_trend(httpd_req_t *req)
{
    trend_point_t points[360];
    const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    const size_t count = trend_copy(points, sizeof(points) / sizeof(*points), now, 300000);
    // Stream a bounded buffer instead of allocating a cJSON tree for up to 360 samples.
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    char chunk[768] = "{\"points\":[";
    size_t used = strlen(chunk);
    for (size_t i = 0; i < count; ++i) {
        if (sizeof chunk - used < 128) {
            if (httpd_resp_send_chunk(req, chunk, used) != ESP_OK) return ESP_FAIL;
            used = 0;
        }
        int32_t age = (int32_t)(now - points[i].stamp_ms);
        char pin[24] = "null", pout[24] = "null";
        if (isfinite(points[i].pin)) snprintf(pin, sizeof pin, "%.8g", (double)points[i].pin);
        if (isfinite(points[i].pout)) snprintf(pout, sizeof pout, "%.8g", (double)points[i].pout);
        int n = snprintf(chunk + used, sizeof chunk - used,
                         "%s{\"age_ms\":%ld,\"pin\":%s,\"pout\":%s}", i ? "," : "",
                         age < 0 ? 0L : (long)age, pin, pout);
        if (n < 0 || (size_t)n + 2 > sizeof chunk - used) return ESP_FAIL;
        used += n;
    }
    memcpy(chunk + used, "]}", 2);
    if (httpd_resp_send_chunk(req, chunk, used + 2) != ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t api_screen(httpd_req_t *req)
{
    uint8_t bytes[1024];
    if (!ui_copy_frame(bytes)) return send_err(req, "OLED 未就绪");
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char *)bytes, sizeof(bytes));
}

static uint32_t boot_id;

static void sample_json(cJSON *item, const fault_sample_t *s)
{
    if (!s->present) return;
    cJSON *v = cJSON_AddObjectToObject(item, "sample");
    if (!v) return;
    cJSON_AddBoolToObject(v, "online", s->online);
    if (s->peak_dw != UINT32_MAX) {
        add_sample(v, "peak", s->peak_dw / 10.0);
        add_sample(v, "peak_ms", s->peak_age_ms);
    }
    if (!s->online) return;
    add_sample(v, "age_ms", s->age_ms);
    cJSON_AddBoolToObject(v, "estimated", s->estimated);
    if (s->word_valid) add_sample(v, "status", s->word);
    if (s->rating_w && s->rating_w != UINT16_MAX) add_sample(v, "rating", s->rating_w);
    if (s->pin_dw != UINT32_MAX) add_sample(v, "pin", s->pin_dw / 10.0);
    if (s->pout_dw != UINT32_MAX) add_sample(v, "pout", s->pout_dw / 10.0);
    if (s->vin_dv != UINT16_MAX) add_sample(v, "vin", s->vin_dv / 10.0);
    if (s->iin_ca != UINT16_MAX) add_sample(v, "iin", s->iin_ca / 100.0);
    if (s->vout_cv != UINT16_MAX) add_sample(v, "vout", s->vout_cv / 100.0);
    if (s->iout_ca != UINT16_MAX) add_sample(v, "iout", s->iout_ca / 100.0);
    if (s->rpm != UINT16_MAX) add_sample(v, "rpm", s->rpm);
    for (int i = 0; i < 3; i++)
        if (s->temp_dc[i] != INT16_MIN) add_sample(v, (const char *[]){"t1", "t2", "t3"}[i], s->temp_dc[i] / 10.0);
}

static void event_json(cJSON *item, const event_t *e, bool errors, const fault_sample_t *sample)
{
    cJSON_AddNumberToObject(item, "utc", e->utc);
    if (errors) sample_json(item, sample);
    if (e->kind == EV_ALARM) {
        alarm_info_t a = alarm_info(e->id);
        cJSON_AddStringToObject(item, "code", a.id);
        cJSON_AddStringToObject(item, "title", a.reason);
        char hint[96];
        alarm_hint(hint, e->id, e->metric);
        cJSON_AddStringToObject(item, "detail", hint);
        cJSON_AddBoolToObject(item, "alarm", true);
        return;
    }
    char title[32], detail[96], code[12];
    event_text(e, title, detail);
    snprintf(code, sizeof code, "%c%03u", errors ? 'E' : 'A', 800 + e->kind);
    cJSON_AddStringToObject(item, "code", code);
    cJSON_AddStringToObject(item, "title", title);
    cJSON_AddStringToObject(item, "detail", detail);
    if (e->kind == EV_CONDITION || e->kind == EV_FAN) {
        cJSON_AddNumberToObject(item, "task", e->id);
        cJSON_AddNumberToObject(item, "value", e->measured);
        cJSON_AddNumberToObject(item, "duration", e->duration);
        cJSON_AddNumberToObject(item, "duration_unit", e->unit);
        if (e->kind == EV_FAN) cJSON_AddNumberToObject(item, "fan", e->fan);
    }
}

// Bound memory use even when both 50-entry lists are full.
static esp_err_t api_events(httpd_req_t *req)
{
    char buf[896];
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    snprintf(buf, sizeof buf, "{\"revision\":%lu,\"actions\":[", (unsigned long)events_revision());
    if (httpd_resp_sendstr_chunk(req, buf) != ESP_OK) return ESP_FAIL;
    for (int errors = 0; errors <= 1; errors++) {
        static event_list_t list; // Serialized HTTP handlers. Keep snapshots off the server stack.
        events_read(errors, &list);
        if (errors && httpd_resp_sendstr_chunk(req, "],\"errors\":[") != ESP_OK) return ESP_FAIL;
        for (unsigned i = 0; i < list.count; i++) {
            cJSON *item = cJSON_CreateObject();
            if (!item) return ESP_FAIL;
            event_json(item, &list.rows[i], errors, &list.samples[i]);
            buf[0] = ',';
            bool ok = cJSON_PrintPreallocated(item, buf + 1, sizeof buf - 1, false);
            cJSON_Delete(item);
            if (!ok || httpd_resp_sendstr_chunk(req, i ? buf : buf + 1) != ESP_OK) return ESP_FAIL;
        }
    }
    if (httpd_resp_sendstr_chunk(req, "]}") != ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t api_clear_events(httpd_req_t *req)
{
    char buf[64];
    if (read_body(req, buf, sizeof buf) < 0) return send_err(req, "请选择日志类型");
    cJSON *j = cJSON_Parse(buf);
    const char *group = j ? jstr(j, "group", "") : "";
    bool errors = !strcmp(group, "errors"), valid = errors || !strcmp(group, "actions");
    cJSON_Delete(j);
    if (!valid) return send_err(req, "请选择日志类型");
    events_clear(errors);
    return send_ok(req);
}

static esp_err_t api_status(httpd_req_t *req)
{
    pmbus_data_t d;
    pmbus_snapshot(&d);
    cJSON *r = cJSON_CreateObject();
    system_info_t sys = system_info_get();
    cJSON_AddNumberToObject(r, "boot_id", boot_id);
    cJSON_AddNumberToObject(r, "event_revision", events_revision());
    cJSON_AddStringToObject(r, "fw", sys.version);
    cJSON_AddStringToObject(r, "build_date", sys.date);
    cJSON_AddStringToObject(r, "build_time", sys.time);
    cJSON_AddStringToObject(r, "idf", sys.idf);
    cJSON_AddStringToObject(r, "chip", sys.chip);
    add_sample(r, "chip_temp", sys.chip_temp);
    add_sample(r, "chip_min", sys.chip_min);
    add_sample(r, "chip_max", sys.chip_max);
    add_sample(r, "chip_mean", sys.chip_mean);
    cJSON_AddNumberToObject(r, "chip_count", sys.temp_count);
    cJSON_AddNumberToObject(r, "chip_temp_seq", sys.temp_seq);
    cJSON_AddStringToObject(r, "vout_note", voltage_note(&d));
    cJSON_AddBoolToObject(r, "vout_estimated", d.vout_estimated);
    cJSON_AddNumberToObject(r, "vout_retries", d.vout_retries);
    cJSON_AddStringToObject(r, "state", psu_ctrl_state_str(psu_ctrl_state()));
    cJSON_AddBoolToObject(r, "ac_ok", psu_ctrl_ac_ok());
    cJSON_AddBoolToObject(r, "pwr_ok", psu_ctrl_pwr_ok());
    cJSON_AddBoolToObject(r, "ps_int_low", psu_ctrl_ps_int_low());
    cJSON_AddBoolToObject(r, "alert", psu_ctrl_alert());
    cJSON_AddStringToObject(r, "fault", psu_ctrl_fault_str(psu_ctrl_fault()));
    bool alert = psu_ctrl_alert();
    uint32_t alarm = alarm_code(&d, psu_ctrl_fault(), alert);
    uint32_t codes[ALARM_CAP];
    unsigned count = alarm_collect(alarm, &d, alert, codes);
    char hint[96];
    cJSON *alarms = cJSON_AddArrayToObject(r, "alarms");
    for (unsigned i = 0; alarms && i < count; i++) {
        alarm_info_t a = alarm_info(codes[i]);
        cJSON *entry = cJSON_CreateObject();
        if (!entry) break;
        cJSON_AddItemToArray(alarms, entry);
        cJSON_AddStringToObject(entry, "code", a.id);
        cJSON_AddStringToObject(entry, "title", a.reason);
        alarm_hint(hint, codes[i], alarm_load_bits(codes[i], &d));
        cJSON_AddStringToObject(entry, "hint", hint);
    }
    alarm_info_t msg = alarm_info(alarm);
    cJSON_AddStringToObject(r, "alarm", msg.reason);
    cJSON_AddStringToObject(r, "alarm_id", msg.id);
    alarm_hint(hint, alarm, alarm_load_bits(alarm, &d));
    cJSON_AddStringToObject(r, "alarm_hint", hint);
    cJSON_AddNumberToObject(r, "alarm_code", alarm);
    cJSON_AddNumberToObject(r, "recovery_seconds", psu_recovery_seconds());
    cJSON_AddStringToObject(r, "recovery_wait", psu_recovery_wait());
    cJSON_AddBoolToObject(r, "oled", ui_ready());
    cJSON_AddStringToObject(r, "reset_cause", system_reset_reason());
    cJSON_AddNumberToObject(r, "nvs_attempts", settings_write_count());
    cJSON_AddNumberToObject(r, "nvs_errors", settings_write_failures());
    pmbus_diag_t bus_diag = pmbus_diagnostics();
    cJSON_AddNumberToObject(r, "oled_khz", ui_oled_khz());
    cJSON_AddNumberToObject(r, "oled_errors", ui_write_errors());
    cJSON_AddNumberToObject(r, "bus_waits", bus_diag.lock_timeouts);
    cJSON_AddNumberToObject(r, "bus_resets", bus_diag.resets);
    cJSON_AddNumberToObject(r, "pm_misses", bus_diag.offline_polls);
    cJSON_AddNumberToObject(r, "pm_max_ms", bus_diag.max_poll_ms);
    cJSON_AddNumberToObject(r, "limit_remaining", psu_limit_seconds());
    shutdown_t stop = sched_next_shutdown();
    static const char *const sources[] = {"none", "sync", "countdown", "timer", "condition", "limit"};
    cJSON_AddStringToObject(r, "shutdown_source", sources[stop.source]);
    cJSON_AddNumberToObject(r, "shutdown_remaining", stop.seconds);
    cJSON_AddBoolToObject(r, "limit_reached", psu_limit_reached());
    uint32_t session = psu_output_seconds();
    add_sample(r, "output_seconds", session == UINT32_MAX ? NAN : (double)session);
    cJSON_AddNumberToObject(r, "current_page", ui_page());
    cJSON_AddNumberToObject(r, "style", deck_get().style);
    cJSON_AddBoolToObject(r, "pmbus_online", d.online);
    cJSON_AddNumberToObject(r, "address", d.address);
    cJSON_AddNumberToObject(r, "profile", d.profile);
    cJSON_AddNumberToObject(r, "failed", d.failed);
    cJSON_AddNumberToObject(r, "polls", d.polls);
    add_sample(r, "age_ms",
               d.last_update_ms ? (double)((uint32_t)(esp_timer_get_time() / 1000) - d.last_update_ms) : NAN);
    add_sample(r, "status_word", d.status_valid ? d.status_word : NAN);
    char flags[144] = "";
    if (d.status_valid) pmbus_status_to_str(d.status_word, flags, sizeof flags);
    cJSON_AddStringToObject(r, "flags", flags);
    const char *status_names[] = {"status_byte",  "status_vout",        "status_iout",
                                  "status_input", "status_temperature", "status_cml",
                                  "status_other", "status_mfr",         "status_fans"};
    for (int i = 0; i < ST_COUNT; i++)
        add_sample(r, status_names[i], d.status[i] >= 0 ? d.status[i] : NAN);
    const char *keys[] = {"vin",      "iin",      "vout",    "iout",    "pin",     "pout",
                          "t1",       "t2",       "t3",      "fan",     "fan2",    "fan_target",
                          "max_iout", "max_pout", "min_vin", "max_vin", "max_iin", "max_pin"};
    _Static_assert(sizeof(keys) / sizeof(*keys) == CHANNEL_COUNT, "channel keys");
    for (int i = 0; i < CHANNEL_COUNT; i++) {
        char key[24];
        add_sample(r, keys[i], d.val[i]);
        snprintf(key, sizeof key, "raw_%s", keys[i]);
        add_sample(r, key, (d.raw_mask & (1u << i)) ? d.raw[i] : NAN);
    }
    add_sample(r, "raw_temp1", d.raw_mask & (1u << TEMP1) ? d.raw[TEMP1] : NAN);
    add_sample(r, "vout_mode", d.vout_mode >= 0 ? d.vout_mode : NAN);
    add_sample(r, "vout_exp",
               d.vout_mode >= 0 && (d.vout_mode < 32 || d.profile == PROFILE_D495) ? vout_exp(d.vout_mode)
                                                                                   : NAN);
    // Show the two *uncalibrated* candidates for troubleshooting without changing the controller.
    bool sample = (d.raw_mask & (1u << VOUT)) && d.raw[VOUT] != 0xffff;
    add_sample(r, "dell_volts", sample ? decode_voltage(d.raw[VOUT], d.vout_mode, PROFILE_D495) : NAN);
    add_sample(r, "linear_volts", sample ? decode_voltage(d.raw[VOUT], d.vout_mode, PROFILE_LINEAR) : NAN);
    add_sample(r, "revision", d.revision >= 0 ? d.revision : NAN);
    add_sample(r, "capability", d.capability >= 0 ? d.capability : NAN);
    static const char *const fan_mode[] = {
        [FAN_PROBE] = "probe", [FAN_PERCENT] = "percent", [FAN_D495] = "d495", [FAN_RPM] = "rpm"};
    cJSON_AddStringToObject(r, "fan_mode", fan_mode[pmbus_fan_mode(&d)]);
    if (settings_lock()) {
        fan_status_t f = sched_fan_status();
        int mode = cooling_get()->mode;
        settings_unlock();
        cJSON_AddNumberToObject(r, "cool_mode", mode);
        cJSON_AddBoolToObject(r, "fan_manual", f.manual);
        cJSON_AddBoolToObject(r, "fan_standby", f.standby);
        cJSON_AddBoolToObject(r, "fan_rule", f.rule);
        cJSON_AddBoolToObject(r, "fan_failed", f.failed);
        cJSON_AddBoolToObject(r, "fan_no_sensor", f.no_sensor);
        add_sample(r, "fan_sent", f.sent >= 0 ? (double)f.sent : NAN);
    }
    add_sample(r, "fan_config", d.fan_config >= 0 ? d.fan_config : NAN);
    add_sample(r, "efficiency", d.efficiency);
    add_sample(r, "loss", d.loss);
    add_sample(r, "load", d.load);
    add_sample(r, "rating", d.rating);
    static const char *const rating_sources[] = {
        [RATING_UNKNOWN] = "unknown", [RATING_MANUAL] = "manual", [RATING_PMBUS] = "pmbus",
        [RATING_MODEL] = "model", [RATING_CONFLICT] = "conflict"};
    cJSON_AddStringToObject(r, "rating_source", rating_sources[d.rating_source]);
    cJSON_AddBoolToObject(r, "vout_ratio", d.vout_ratio);
    add_sample(r, "peak", d.peak);
    add_sample(r, "energy", d.energy_wh);
    add_sample(r, "energy_ah", d.energy_ah);
    add_sample(r, "input_wh", d.input_wh);
    cJSON_AddStringToObject(r, "mfr_id", d.mfr_id);
    cJSON_AddStringToObject(r, "mfr_model", d.mfr_model);
    cJSON_AddStringToObject(r, "mfr_rev", d.mfr_rev);
    cJSON_AddStringToObject(r, "mfr_serial", d.mfr_serial);
    cJSON_AddStringToObject(r, "mfr_location", d.mfr_location);
    cJSON_AddStringToObject(r, "mfr_date", d.mfr_date);
    const esp_partition_t *slot = esp_ota_get_running_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);
    cJSON_AddStringToObject(r, "slot", slot ? slot->label : "");
    cJSON_AddNumberToObject(r, "slot_size", next ? next->size : 0);
    bool cda = false;
    uint32_t cdr = 0;
    sched_countdown_get(&cda, &cdr);
    cJSON_AddBoolToObject(r, "cd_active", cda);
    cJSON_AddNumberToObject(r, "cd_remaining", cdr);

    wifi_status_t ws;
    wifi_mgr_get_status(&ws);
    cJSON_AddBoolToObject(r, "wifi_started", ws.started);
    float tx = wifi_mgr_tx_limit_dbm();
    add_sample(r, "ap_tx_dbm", *ws.ap_ip ? tx : NAN);
    add_sample(r, "tx_dbm", tx);
    add_sample(r, "sta_rssi", wifi_mgr_rssi());
    cJSON_AddBoolToObject(r, "temporary_ap", ws.temporary_ap);
    esp_pm_config_t pm;
    if (esp_pm_get_configuration(&pm) == ESP_OK) {
        add_sample(r, "cpu_min_mhz", pm.min_freq_mhz);
        add_sample(r, "cpu_max_mhz", pm.max_freq_mhz);
    }
    wifi_issue_t issues[SAVED_WIFI_MAX];
    char trying[33];
    unsigned nissues = wifi_mgr_issues(issues, SAVED_WIFI_MAX, trying);
    cJSON_AddStringToObject(r, "connecting_ssid", trying);
    cJSON *failures = cJSON_AddArrayToObject(r, "wifi_errors");
    for (unsigned i = 0; i < nissues; ++i) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "name", issues[i].ssid);
        cJSON_AddNumberToObject(item, "code", issues[i].reason);
        cJSON_AddStringToObject(item, "message", wifi_failure_text(issues[i].reason));
        cJSON_AddItemToArray(failures, item);
    }
    cJSON_AddBoolToObject(r, "sta_connected", ws.sta_connected);
    cJSON_AddStringToObject(r, "connected_ssid", ws.sta_connected ? ws.sta_ssid : "");
    cJSON_AddBoolToObject(r, "clock_ready", wifi_mgr_clock_ready());
    cJSON_AddStringToObject(r, "ap_name", wifi_mgr_ssid());
    cJSON_AddStringToObject(r, "device_id", wifi_mgr_id());
    cJSON_AddStringToObject(r, "sta_ip", ws.sta_ip);
    cJSON_AddStringToObject(r, "ap_ip", ws.ap_ip);

    cJSON_AddNumberToObject(r, "uptime", sys.uptime);
    cJSON_AddNumberToObject(r, "time", (double)time(NULL));
    cJSON_AddNumberToObject(r, "free_heap", sys.free_heap);
    cJSON_AddNumberToObject(r, "min_heap", esp_get_minimum_free_heap_size());
    cJSON_AddNumberToObject(r, "largest_heap", heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    return send_json(req, r);
}

/* ---------------- power / faults ---------------- */

static esp_err_t api_power(httpd_req_t *req)
{
    char buf[160];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");
    if (!cJSON_IsBool(cJSON_GetObjectItem(j, "on"))) {
        cJSON_Delete(j);
        return send_err(req, "on required");
    }
    bool on = jbool(j, "on", false);
    cJSON_Delete(j);
    if (on && (!psu_ctrl_ac_ok() || psu_ctrl_state() != PSU_STATE_OFF || psu_maintenance()))
        return send_err(req, "请确认输入供电正常且设备处于待机");
    if (on)
        psu_ctrl_post_on();
    else
        psu_ctrl_post_off();
    ESP_LOGI(TAG, "web: power %s requested", on ? "ON" : "OFF");
    return send_ok(req);
}

static esp_err_t api_clear_faults(httpd_req_t *req)
{
    psu_ctrl_post_clear_faults();
    pmbus_data_t d;
    pmbus_snapshot(&d);
    if (d.online && pmbus_clear_faults() != ESP_OK)
        return send_err(req, "已请求清除本机锁存，电源未确认清除命令");
    return send_ok(req);
}

static bool cooling_byte(const cJSON *item, uint8_t *out)
{
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble) || item->valuedouble != item->valueint ||
        item->valueint < 0 || item->valueint > 100) return false;
    *out = (uint8_t)item->valueint;
    return true;
}

static esp_err_t api_cooling(httpd_req_t *req)
{
    char buf[384];
    if (read_body(req, buf, sizeof buf) < 0) return send_err(req, "温控参数不完整");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "温控格式错误");
    cooling_t next = {.version = COOL_VERSION};
    cJSON *temp = cJSON_GetObjectItem(j, "temp"), *speed = cJSON_GetObjectItem(j, "speed");
    bool ok = cooling_byte(cJSON_GetObjectItem(j, "mode"), &next.mode) &&
              cooling_byte(cJSON_GetObjectItem(j, "source"), &next.source) &&
              cooling_byte(cJSON_GetObjectItem(j, "fixed"), &next.fixed) &&
              cJSON_IsArray(temp) && cJSON_GetArraySize(temp) == COOL_POINTS &&
              cJSON_IsArray(speed) && cJSON_GetArraySize(speed) == COOL_POINTS;
    for (int i = 0; ok && i < COOL_POINTS; i++) {
        ok = cooling_byte(cJSON_GetArrayItem(temp, i), &next.temp[i]) &&
             cooling_byte(cJSON_GetArrayItem(speed, i), &next.speed[i]);
    }
    cJSON_Delete(j);
    if (!ok || !cooling_valid(&next)) return send_err(req, "温度固定为 10–100 ℃，每隔 10 ℃ 一点，风扇比例须为 1–100%");
    if (!settings_lock()) return send_err(req, "设备忙，请重试");
    bool saved = cooling_save(&next);
    if (saved) sched_fan_resume();
    settings_unlock();
    return saved ? send_ok(req) : send_err(req, "温控设置保存失败，已保留原配置");
}

static esp_err_t api_fan(httpd_req_t *req)
{
    char buf[160];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");
    double pct = jnum(j, "percent", NAN);
    bool standby = cJSON_IsTrue(cJSON_GetObjectItem(j, "standby"));
    cJSON_Delete(j);
    if (!isfinite(pct) || pct < 0 || pct > 100 || pct != floor(pct))
        return send_err(req, "请输入 0–100 的整数，0 表示系统自动");
    if (psu_ctrl_state() != (standby ? PSU_STATE_OFF : PSU_STATE_ON))
        return send_err(req, "输出状态已变化，请重新确认调速目标");
    if (!settings_lock()) return send_err(req, "设备忙，请重试");
    bool rule = !standby && sched_fan_status().rule;
    esp_err_t result = standby ? sched_fan_standby((uint8_t)pct) : sched_fan_manual((uint8_t)pct);
    settings_unlock();
    if (rule) return send_err(req, "风扇规则正在生效，暂停规则后可手动调速");
    if (standby && result == ESP_ERR_INVALID_STATE)
        return send_err(req, "待机调速未执行。请确认 AC 正常、PWR_OK 已释放且 PMBus 状态稳定。");
    if (result == ESP_ERR_INVALID_STATE)
        return send_err(req, "输出未就绪或总线不可用，请核对输出状态和 PMBus 连接。");
    if (result == ESP_ERR_NOT_SUPPORTED) return send_err(req, "风扇使用 RPM 转速模式，已取消百分比写入。");
    if (result == ESP_ERR_INVALID_RESPONSE)
        return send_err(
            req, "未确认风扇支持百分比调速。若实物为 D495E-S1，请在待机时到设备设置选择 D495E-S1 解码。");
    if (result != ESP_OK) return send_err(req, standby ? "待机指令未确认，电源可能不支持待机调速。"
                                                     : "电源未确认 0x3B 风扇命令，请检查 PMBus 和电源告警。");
    return send_ok(req);
}

static esp_err_t api_factory_reset(httpd_req_t *req)
{
    char body[64];
    if (read_body(req, body, sizeof body) < 0) return send_err(req, "需要确认重置");
    cJSON *j = cJSON_Parse(body);
    bool confirmed = cJSON_IsObject(j) && !strcmp(jstr(j, "confirm", ""), "RESET");
    cJSON_Delete(j);
    if (!confirmed) return send_err(req, "请输入 RESET 确认");
    if (!psu_maintenance_begin(MAINT_REBOOT)) return send_err(req, "请先关闭输出并清除故障");
    if (!settings_lock()) {
        psu_maintenance_end();
        return send_err(req, "设备忙，请重试");
    }
    if (!settings_factory_reset()) {
        settings_unlock();
        psu_maintenance_end();
        return send_err(req, "重置失败，请检查配置存储");
    }
    // Keep the settings lock through restart so pending tasks and logs cannot repopulate NVS.
    send_ok(req);
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
    return ESP_OK;
}

static esp_err_t api_reboot(httpd_req_t *req)
{
    if (!psu_maintenance_begin(MAINT_REBOOT)) return send_err(req, "请先关闭输出并清除故障");
    send_ok(req);
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
    return ESP_OK;
}

/* ---------------- settings ---------------- */

static esp_err_t api_settings_get(httpd_req_t *req)
{
    if (!settings_lock()) return send_err(req, "busy");
    app_settings_t view = *settings_get();
    cooling_t cool = *cooling_get();
    settings_unlock();
    app_settings_t *c = &view;
    cJSON *r = cJSON_CreateObject();
    cJSON *policy = cJSON_AddObjectToObject(r, "cooling");
    cJSON_AddNumberToObject(policy, "mode", cool.mode);
    cJSON_AddNumberToObject(policy, "source", cool.source);
    cJSON_AddNumberToObject(policy, "fixed", cool.fixed);
    cJSON *temp = cJSON_AddArrayToObject(policy, "temp"), *speed = cJSON_AddArrayToObject(policy, "speed");
    for (int i = 0; i < COOL_POINTS; i++) {
        cJSON_AddItemToArray(temp, cJSON_CreateNumber(cool.temp[i]));
        cJSON_AddItemToArray(speed, cJSON_CreateNumber(cool.speed[i]));
    }
    cJSON_AddBoolToObject(r, "password_set", access_enabled());
    deck_settings_t deck = deck_get();
    cJSON_AddNumberToObject(r, "tx_dbm", deck.tx_dbm);
    cJSON_AddBoolToObject(r, "standby_eco", deck.standby_eco);
    cJSON_AddBoolToObject(r, "wifi_enabled", c->wifi_enabled);
    cJSON_AddStringToObject(r, "sta_ssid", c->router.ssid);
    cJSON_AddStringToObject(r, "sta_pass_set", c->router.pass[0] ? "yes" : "");
    cJSON_AddNumberToObject(r, "router_limit", SAVED_WIFI_MAX);
    cJSON *routers = cJSON_AddArrayToObject(r, "routers");
    for (unsigned i = 0; i < SAVED_WIFI_MAX; ++i) {
        const saved_wifi_t *ap = router_at(c, i);
        if (!*ap->ssid) break;
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "name", ap->ssid);
        cJSON_AddBoolToObject(item, "locked", *ap->pass != 0);
        cJSON_AddItemToArray(routers, item);
    }
    cJSON_AddBoolToObject(r, "ap_enabled", c->ap_enabled);
    cJSON_AddBoolToObject(r, "keep_ap", c->keep_ap);
    char ap_name[33];
    wifi_mgr_configured_name(ap_name);
    cJSON_AddStringToObject(r, "ap_ssid", ap_name);
    cJSON_AddStringToObject(r, "ap_pass_set", c->ap_pass[0] ? "yes" : "");
    cJSON_AddNumberToObject(r, "brightness", c->brightness);
    cJSON_AddBoolToObject(r, "auto_power_on", deck.boot_mode == POWER_START);
    return send_json(req, r);
}

static esp_err_t api_settings_post(httpd_req_t *req)
{
    char buf[768];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");

    if (!settings_lock()) {
        cJSON_Delete(j);
        return send_err(req, "busy");
    }
    deck_settings_t old_deck = deck_get(), next_deck = old_deck;
    cJSON *tx = cJSON_GetObjectItem(j, "tx_dbm");
    cJSON *eco = cJSON_GetObjectItem(j, "standby_eco");
    if ((tx && (!cJSON_IsNumber(tx) || tx->valuedouble != tx->valueint || !radio_power_valid(tx->valueint))) ||
        (eco && !cJSON_IsBool(eco))) {
        settings_unlock();
        cJSON_Delete(j);
        return send_err(req, "无效的发射功率或节能设置");
    }
    if (tx) next_deck.tx_dbm = tx->valueint;
    if (eco) next_deck.standby_eco = cJSON_IsTrue(eco);
    app_settings_t next = *settings_get();
    app_settings_t *c = &next;
    cJSON *v;
    if ((v = cJSON_GetObjectItem(j, "wifi_enabled")) && cJSON_IsBool(v)) c->wifi_enabled = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItem(j, "keep_ap")) && cJSON_IsBool(v)) c->keep_ap = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItem(j, "ap_enabled")) && cJSON_IsBool(v)) c->ap_enabled = cJSON_IsTrue(v);
    const char *forget = jstr(j, "forget_ssid", NULL);
    const char *name = jstr(j, "sta_ssid", NULL);
    const char *pass = jstr(j, "sta_pass", NULL);
    if ((forget && (name || pass || !router_update(c, forget, NULL, true))) ||
        (!forget && (name || pass) && !router_update(c, name ? name : c->router.ssid, pass, false))) {
        settings_unlock();
        cJSON_Delete(j);
        return send_err(req, "请检查 Wi-Fi 名称、密码或已保存数量");
    }
    if (forget && !*c->router.ssid && c->wifi_enabled) {
        if (!c->ap_enabled) {
            settings_unlock();
            cJSON_Delete(j);
            return send_err(req, "请先启用设备热点，再移除最后一个网络");
        }
        c->keep_ap = false;
    }
    if ((v = cJSON_GetObjectItem(j, "ap_ssid"))) {
        if (!cJSON_IsString(v) || !*v->valuestring || strlen(v->valuestring) > 32) {
            settings_unlock();
            cJSON_Delete(j);
            return send_err(req, "热点名称需为 1–32 字节");
        }
        next_deck.suffix_len = 0;
        strlcpy(c->ap_ssid, strcmp(v->valuestring, wifi_mgr_id()) ? v->valuestring : "", sizeof c->ap_ssid);
    }
    if ((v = cJSON_GetObjectItem(j, "ap_pass")) && cJSON_IsString(v))
        strlcpy(c->ap_pass, v->valuestring, sizeof(c->ap_pass));
    if ((v = cJSON_GetObjectItem(j, "brightness")) && cJSON_IsNumber(v)) {
        int b = v->valueint;
        if (b < 0) b = 0;
        if (b > 100) b = 100;
        c->brightness = (uint8_t)b;
    }
    if ((v = cJSON_GetObjectItem(j, "auto_power_on")) && cJSON_IsBool(v)) {
        c->auto_power_on = cJSON_IsTrue(v);
        next_deck.boot_mode = c->auto_power_on ? POWER_START : POWER_STANDBY;
    }
    bool entering_offline = !c->ap_enabled && !c->wifi_enabled &&
                            (settings_get()->ap_enabled || settings_get()->wifi_enabled);
    if ((entering_offline && !cJSON_IsTrue(cJSON_GetObjectItem(j, "confirm_offline"))) ||
        (!c->ap_enabled && c->wifi_enabled && !*c->router.ssid) ||
        (*c->ap_pass && (strlen(c->ap_pass) < 8 || strlen(c->ap_pass) > 63)) ||
        strlen(jstr(j, "sta_ssid", "")) > 32 || strlen(jstr(j, "sta_pass", "")) > 63) {
        settings_unlock();
        cJSON_Delete(j);
        return send_err(req, "请检查热点名称、路由器名称、密码或离线确认");
    }
    app_settings_t original = *settings_get();
    *settings_get() = next;
    bool changed_radio = next_deck.boot_mode != old_deck.boot_mode || next_deck.suffix_len != old_deck.suffix_len || next_deck.tx_dbm != old_deck.tx_dbm ||
                         next_deck.standby_eco != old_deck.standby_eco;
    bool saved = (!changed_radio || deck_save(&next_deck)) && settings_save();
    if (!saved) {
        *settings_get() = original;
        if (changed_radio) deck_save(&old_deck);
    }
    settings_unlock();
    cJSON_Delete(j);
    if (!saved) return send_err(req, "设置写入失败，已恢复原值");
    ESP_LOGI(TAG, "web: settings saved");
    return send_ok(req);
}

static esp_err_t api_deck_get(httpd_req_t *req)
{
    deck_settings_t d = deck_get();
    cJSON *r = cJSON_CreateObject();
#define FIELD(k) add_sample(r, #k, d.k)
    FIELD(style);
    FIELD(oled_color);
    FIELD(oled_fast);
    FIELD(web_slow);
    FIELD(web_direct);
    FIELD(start_page);
    FIELD(click);
    FIELD(double_click);
    FIELD(triple_click);
    FIELD(hold_ms);
    FIELD(cycle_s);
    FIELD(dim_s);
    FIELD(max_minutes);
    FIELD(saver_s);
    FIELD(saver_on_s);
    add_sample(r, "saver_mode", saver_standby(d.saver_mode));
    add_sample(r, "saver_on", saver_running(d.saver_mode));
    FIELD(scroll_speed);
    FIELD(rated_w);
    FIELD(profile);
    FIELD(address);
    FIELD(extended);
    FIELD(self_test);
    FIELD(boot_mode);
    FIELD(fast_boot);
    FIELD(ac_recover);
    FIELD(ac_delay);
    FIELD(temp3_offset);
    FIELD(linear_offset);
#undef FIELD
    page_order_t order = page_order_get();
    cJSON *a = cJSON_AddArrayToObject(r, "pages");
    for (int i = 0; i < PAGE_COUNT; ++i)
        cJSON_AddItemToArray(a, cJSON_CreateNumber(order.ids[i]));
    return send_json(req, r);
}

static esp_err_t api_deck_post(httpd_req_t *req)
{
    char buf[640];
    if (read_body(req, buf, sizeof buf) < 0) return send_err(req, "配置过长");
    cJSON *j = cJSON_Parse(buf);
    if (!cJSON_IsObject(j) || !settings_lock()) {
        cJSON_Delete(j);
        return send_err(req, "配置不可用");
    }
    deck_settings_t d = deck_get(), before = d;
    int page = -1;
    bool ok = true;
    cJSON *v;
    cJSON_ArrayForEach(v, j)
    {
        if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble)) {
            ok = false;
            break;
        }
        double n = v->valuedouble;
        if (!strcmp(v->string, "temp3_offset")) {
            d.temp3_offset = n;
            continue;
        }
        if (!strcmp(v->string, "linear_offset")) {
            d.linear_offset = n;
            continue;
        }
        if (n < 0 || n > 65535 || n != floor(n)) {
            ok = false;
            break;
        }
        if (!strcmp(v->string, "page")) {
            if (n >= PAGE_COUNT) ok = false;
            page = (int)n;
            continue;
        }
        // Validate against the storage width before narrowing a JSON number.
#define SET_FIELD(k)                                                                                         \
    if (!strcmp(v->string, #k)) {                                                                            \
        if (sizeof(d.k) == 1 && n > 255)                                                                     \
            ok = false;                                                                                      \
        else                                                                                                 \
            d.k = (uint16_t)n;                                                                               \
        continue;                                                                                            \
    }
        SET_FIELD(style);
        SET_FIELD(oled_color);
        SET_FIELD(oled_fast);
        SET_FIELD(web_slow);
        SET_FIELD(web_direct);
        SET_FIELD(start_page);
        SET_FIELD(click);
        SET_FIELD(double_click);
        SET_FIELD(triple_click);
        SET_FIELD(hold_ms);
        SET_FIELD(cycle_s);
        SET_FIELD(dim_s);
        SET_FIELD(max_minutes);
        SET_FIELD(saver_s);
        SET_FIELD(saver_on_s);
        if (!strcmp(v->string, "saver_mode") || !strcmp(v->string, "saver_on")) {
            if (n >= SAVER_COUNT) ok = false;
            else if (!strcmp(v->string, "saver_on"))
                d.saver_mode = saver_standby(d.saver_mode) | ((uint8_t)n << 4);
            else
                d.saver_mode = (d.saver_mode & 0xf0) | (uint8_t)n;
            continue;
        }
        SET_FIELD(scroll_speed);
        SET_FIELD(rated_w);
        SET_FIELD(profile);
        SET_FIELD(address);
        SET_FIELD(extended);
        SET_FIELD(self_test);
        SET_FIELD(boot_mode);
        SET_FIELD(fast_boot);
        SET_FIELD(ac_recover);
        SET_FIELD(ac_delay);
#undef SET_FIELD
        ok = false;
    }
    if (d.profile != deck_get().profile && psu_ctrl_state() != PSU_STATE_OFF) ok = false;
    ok = ok && (!memcmp(&before, &d, sizeof d) || deck_save(&d));
    if (ok && page >= 0) ui_preview(-1, page);
    settings_unlock();
    cJSON_Delete(j);
    if (!ok) return send_err(req, "保存失败，请检查范围。更换解码需先待机");
    pmbus_refresh();
    return send_ok(req);
}

/* ---------------- tasks ---------------- */

static esp_err_t api_tasks_get(httpd_req_t *req)
{
    if (!settings_lock()) return send_err(req, "busy");
    app_settings_t view = *settings_get();
    settings_unlock();
    app_settings_t *c = &view;
    cJSON *r = cJSON_CreateObject();
    bool cda = false;
    uint32_t cdr = 0;
    sched_countdown_get(&cda, &cdr);
    cJSON_AddBoolToObject(r, "cd_active", cda);
    cJSON_AddNumberToObject(r, "cd_remaining", cdr);
    cJSON_AddNumberToObject(r, "now", (double)time(NULL));

    cJSON *pa = cJSON_AddArrayToObject(r, "period");
    for (int i = 0; i < c->period_count; i++) {
        period_task_t *t = &c->period_tasks[i];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", t->id);
        cJSON_AddNumberToObject(o, "type", t->type);
        cJSON_AddNumberToObject(o, "sh", t->start_hour);
        cJSON_AddNumberToObject(o, "sm", t->start_minute);
        cJSON_AddNumberToObject(o, "eh", t->end_hour);
        cJSON_AddNumberToObject(o, "em", t->end_minute);
        cJSON_AddNumberToObject(o, "repeat", t->repeat);
        cJSON_AddNumberToObject(o, "weekdays", t->weekdays);
        cJSON_AddBoolToObject(o, "enabled", t->enabled);
        cJSON_AddItemToArray(pa, o);
    }
    cJSON *ca = cJSON_AddArrayToObject(r, "condition");
    for (int i = 0; i < c->cond_count; i++) {
        cond_task_t *t = &c->cond_tasks[i];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", t->id);
        cJSON_AddNumberToObject(o, "domain", t->domain);
        cJSON_AddNumberToObject(o, "quantity", t->quantity);
        cJSON_AddNumberToObject(o, "compare", t->compare);
        cJSON_AddNumberToObject(o, "action", t->action);
        cJSON_AddNumberToObject(o, "threshold", t->threshold);
        cJSON_AddNumberToObject(o, "duration", t->duration);
        cJSON_AddNumberToObject(o, "duration_unit", t->duration_unit);
        cJSON_AddNumberToObject(o, "minutes", duration_seconds(t) / 60.0);
        cJSON_AddNumberToObject(o, "fan_percent", t->fan_percent);
        cJSON_AddBoolToObject(o, "enabled", t->enabled);
        cJSON_AddItemToArray(ca, o);
    }
    return send_json(req, r);
}

static bool commit_tasks(const app_settings_t *original)
{
    bool saved = settings_save();
    if (saved)
        sched_notify_tasks_changed();
    else
        *settings_get() = *original;
    settings_unlock();
    return saved;
}

static esp_err_t api_period_add(httpd_req_t *req)
{
    if (!wifi_mgr_clock_ready()) return send_err(req, "请先连接路由器并完成网络校时");
    char buf[512];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");

    if (!settings_lock()) {
        cJSON_Delete(j);
        return send_err(req, "busy");
    }
    app_settings_t *c = settings_get();
    if (c->period_count >= MAX_PERIOD_TASKS) {
        settings_unlock();
        cJSON_Delete(j);
        return send_err(req, "period task list full");
    }
    app_settings_t original = *c;
    period_task_t t;
    memset(&t, 0, sizeof(t));
    int type = jint(j, "type", -1), repeat = jint(j, "repeat", -1);
    int sh = jint(j, "sh", -1), sm = jint(j, "sm", -1), eh = jint(j, "eh", 0), em = jint(j, "em", 0);
    int days = jint(j, "weekdays", 127);
    if (type < 0 || type > PTASK_OFF || repeat < 0 || repeat > PREPEAT_WEEKLY || sh < 0 || sh > 23 ||
        sm < 0 || sm > 59 || eh < 0 || eh > 23 || em < 0 || em > 59 ||
        (type == PTASK_PERIOD && sh == eh && sm == em) || days < 0 || days > 127 ||
        (repeat == PREPEAT_WEEKLY && !days)) {
        settings_unlock();
        cJSON_Delete(j);
        return send_err(req, "invalid schedule");
    }
    t.id = c->next_task_id++;
    t.type = type;
    t.repeat = repeat;
    t.start_hour = sh;
    t.start_minute = sm;
    t.end_hour = eh;
    t.end_minute = em;
    t.weekdays = days;
    t.enabled = true;
    c->period_tasks[c->period_count++] = t;
    uint32_t id = t.id;
    bool saved = commit_tasks(&original);
    cJSON_Delete(j);
    if (!saved) return send_err(req, "任务写入失败，已恢复原值");
    ESP_LOGI(TAG, "web: period task #%lu added", (unsigned long)id);
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", true);
    cJSON_AddNumberToObject(r, "id", id);
    return send_json(req, r);
}

static esp_err_t api_cond_add(httpd_req_t *req)
{
    char buf[512];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");

    if (!settings_lock()) {
        cJSON_Delete(j);
        return send_err(req, "busy");
    }
    app_settings_t *c = settings_get();
    if (c->cond_count >= MAX_COND_TASKS) {
        settings_unlock();
        cJSON_Delete(j);
        return send_err(req, "condition task list full");
    }
    app_settings_t original = *c;
    cond_task_t t;
    memset(&t, 0, sizeof(t));
    int domain = jint(j, "domain", -1), quantity = jint(j, "quantity", -1), cmp = jint(j, "compare", -1);
    int action = jint(j, "action", CACTION_SHUTDOWN), fan_percent = jint(j, "fan_percent", 0);
    double duration = jnum(j, "duration", jnum(j, "minutes", action == CACTION_FAN ? 0 : -1));
    double unit = jnum(j, "duration_unit", HOLD_MINUTES);
    double threshold = jnum(j, "threshold", NAN);
    bool valid_source = (domain == CDOM_INPUT || domain == CDOM_OUTPUT)
                            ? (quantity >= 0 && quantity <= (domain == CDOM_INPUT ? CQUANT_KWH : CQUANT_RPM))
                            : (domain == CDOM_THERMAL && quantity >= CTHERM_MEAN && quantity <= CTHERM_CHIP);
    if (!valid_source || cmp < 0 || cmp > CCMP_GT || action < CACTION_SHUTDOWN || action > CACTION_FAN ||
        !isfinite(unit) || unit < 0 || unit > HOLD_HOURS || floor(unit) != unit ||
        !isfinite(duration) || duration < 0 || duration > (unit == HOLD_HOURS ? 1000 : 60000) ||
        floor(duration) != duration ||
        (action == CACTION_FAN && (fan_percent < 0 || fan_percent > 100)) || !isfinite(threshold) ||
        (domain == CDOM_THERMAL && quantity == CTHERM_CHIP ? (threshold < -10 || threshold > 80)
                                                          : (threshold < 0 || threshold > 100000))) {
        settings_unlock();
        cJSON_Delete(j);
        return send_err(req, "invalid condition");
    }
    t.id = c->next_task_id++;
    t.enabled = true;
    t.domain = domain;
    t.quantity = quantity;
    t.compare = cmp;
    t.action = (uint8_t)action;
    t.threshold = (float)threshold;
    t.duration = (uint16_t)duration;
    t.duration_unit = (uint8_t)unit;
    t.fan_percent = (uint8_t)fan_percent;
    c->cond_tasks[c->cond_count++] = t;
    uint32_t id = t.id;
    bool saved = commit_tasks(&original);
    cJSON_Delete(j);
    if (!saved) return send_err(req, "任务写入失败，已恢复原值");
    ESP_LOGI(TAG, "web: condition task #%lu added", (unsigned long)id);
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", true);
    cJSON_AddNumberToObject(r, "id", id);
    return send_json(req, r);
}

static int remove_period_by_id(uint32_t id)
{
    app_settings_t *c = settings_get();
    for (int i = 0; i < c->period_count; i++) {
        if (c->period_tasks[i].id == id) {
            for (int k = i; k < c->period_count - 1; k++)
                c->period_tasks[k] = c->period_tasks[k + 1];
            c->period_count--;
            return 0;
        }
    }
    return -1;
}

static int remove_cond_by_id(uint32_t id)
{
    app_settings_t *c = settings_get();
    for (int i = 0; i < c->cond_count; i++) {
        if (c->cond_tasks[i].id == id) {
            for (int k = i; k < c->cond_count - 1; k++)
                c->cond_tasks[k] = c->cond_tasks[k + 1];
            c->cond_count--;
            return 0;
        }
    }
    return -1;
}

static esp_err_t api_task_delete(httpd_req_t *req, bool period)
{
    char buf[256];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");
    uint32_t id = (uint32_t)jint(j, "id", 0);
    cJSON_Delete(j);
    if (!settings_lock()) return send_err(req, "busy");
    app_settings_t original = *settings_get();
    int rc = period ? remove_period_by_id(id) : remove_cond_by_id(id);
    if (rc != 0) {
        settings_unlock();
        return send_err(req, "id not found");
    }
    if (!commit_tasks(&original)) return send_err(req, "任务写入失败，已恢复原值");
    return send_ok(req);
}

static esp_err_t api_period_delete(httpd_req_t *r)
{
    return api_task_delete(r, true);
}
static esp_err_t api_cond_delete(httpd_req_t *r)
{
    return api_task_delete(r, false);
}

static esp_err_t api_task_toggle(httpd_req_t *req, bool period)
{
    char buf[256];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");
    uint32_t id = (uint32_t)jint(j, "id", 0);
    cJSON_Delete(j);
    if (!settings_lock()) return send_err(req, "busy");
    app_settings_t *c = settings_get();
    app_settings_t original = *c;
    bool found = false;
    if (period) {
        for (int i = 0; i < c->period_count; i++) {
            if (c->period_tasks[i].id == id) {
                if (!c->period_tasks[i].enabled && !wifi_mgr_clock_ready()) {
                    settings_unlock();
                    return send_err(req, "请先联网校时再启用");
                }
                c->period_tasks[i].enabled = !c->period_tasks[i].enabled;
                if (c->period_tasks[i].enabled) c->period_tasks[i].fired = false;
                found = true;
                break;
            }
        }
    } else {
        for (int i = 0; i < c->cond_count; i++) {
            if (c->cond_tasks[i].id == id) {
                c->cond_tasks[i].enabled = !c->cond_tasks[i].enabled;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        settings_unlock();
        return send_err(req, "id not found");
    }
    if (!commit_tasks(&original)) return send_err(req, "任务写入失败，已恢复原值");
    return send_ok(req);
}

static esp_err_t api_period_toggle(httpd_req_t *r)
{
    return api_task_toggle(r, true);
}
static esp_err_t api_cond_toggle(httpd_req_t *r)
{
    return api_task_toggle(r, false);
}

static esp_err_t api_tasks_clear(httpd_req_t *req)
{
    if (!settings_lock()) return send_err(req, "busy");
    app_settings_t *c = settings_get();
    app_settings_t original = *c;
    c->period_count = 0;
    c->cond_count = 0;
    if (!commit_tasks(&original)) return send_err(req, "任务写入失败，已恢复原值");
    return send_ok(req);
}

/* ---------------- calibration offsets ---------------- */

/* cJSON prints doubles at full precision, so a 32-bit float like 0.383f turns
 * into 0.382999986... in the web UI.  Round the offsets to 4 decimals. */
static double cal_round(float v)
{
    double d = (double)v * 10000.0;
    d = (d >= 0.0) ? (double)(long long)(d + 0.5) : -(double)(long long)(-d + 0.5);
    return d / 10000.0;
}

static esp_err_t api_cal_get(httpd_req_t *req)
{
    calibration_t *c = settings_get_cal();
    cJSON *r = cJSON_CreateObject();
    cJSON_AddNumberToObject(r, "vout", cal_round(c->vout));
    cJSON_AddNumberToObject(r, "iout", cal_round(c->iout));
    cJSON_AddNumberToObject(r, "vin", cal_round(c->vin));
    cJSON_AddNumberToObject(r, "iin", cal_round(c->iin));
    cJSON_AddNumberToObject(r, "pout", cal_round(c->pout));
    cJSON_AddNumberToObject(r, "pin", cal_round(c->pin));
    cJSON_AddNumberToObject(r, "temp1", cal_round(c->temp1));
    cJSON_AddNumberToObject(r, "temp2", cal_round(c->temp2));
    return send_json(req, r);
}

static esp_err_t api_cal_post(httpd_req_t *req)
{
    char buf[512];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");

    calibration_t copy = *settings_get_cal();
    calibration_t *c = &copy;
    struct {
        const char *k;
        float *p;
        float lim;
    } map[] = {
        {"vout", &c->vout, 10.0f},    {"iout", &c->iout, 100.0f},   {"vin", &c->vin, 100.0f},
        {"iin", &c->iin, 50.0f},      {"pout", &c->pout, 2000.0f},  {"pin", &c->pin, 2000.0f},
        {"temp1", &c->temp1, 100.0f}, {"temp2", &c->temp2, 100.0f},
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        cJSON *v = cJSON_GetObjectItem(j, map[i].k);
        if (cJSON_IsNumber(v)) {
            float f = (float)v->valuedouble;
            if (f > -map[i].lim && f < map[i].lim) {
                *map[i].p = f;
            } else {
                cJSON_Delete(j);
                return send_err(req, "校准值超出范围");
            }
        }
    }
    if (!settings_lock()) {
        cJSON_Delete(j);
        return send_err(req, "busy");
    }
    calibration_t original = *settings_get_cal();
    *settings_get_cal() = copy;
    bool saved = settings_save_cal();
    if (!saved) *settings_get_cal() = original;
    settings_unlock();
    if (!saved) {
        cJSON_Delete(j);
        return send_err(req, "校准写入失败，已恢复原值");
    }
    pmbus_refresh();
    cJSON_Delete(j);
    ESP_LOGI(TAG, "web: calibration saved (vout=%.3f iout=%.3f vin=%.3f iin=%.3f)", c->vout, c->iout, c->vin,
             c->iin);
    return send_ok(req);
}

/* ---------------- OTA (POST /api/ota, raw firmware image as body) ---------------- */

static esp_err_t receive_ota(httpd_req_t *req)
{
    const esp_partition_t *update = esp_ota_get_next_update_partition(NULL);
    if (!update) {
        return send_err(req, "no OTA partition");
    }
    if (req->content_len < 65536 || req->content_len > update->size) {
        return send_err(req, "bad image size");
    }
    ESP_LOGW(TAG, "OTA start: %u bytes -> partition '%s' @0x%lx", (unsigned)req->content_len, update->label,
             (unsigned long)update->address);

    esp_ota_handle_t handle = 0;
    esp_err_t err = esp_ota_begin(update, OTA_SIZE_UNKNOWN, &handle);
    if (err != ESP_OK) {
        return send_err(req, esp_err_to_name(err));
    }
    char *buf = malloc(4096);
    if (!buf) {
        esp_ota_abort(handle);
        return send_err(req, "oom");
    }

    size_t remaining = req->content_len;
    int retries = 0;
    while (remaining > 0) {
        int r = httpd_req_recv(req, buf, remaining < 4096 ? remaining : 4096);
        if (r == HTTPD_SOCK_ERR_TIMEOUT && ++retries < 3) {
            continue;
        }
        if (r <= 0) {
            free(buf);
            esp_ota_abort(handle);
            ESP_LOGE(TAG, "OTA recv failed (%d) at %u bytes remaining", r, (unsigned)remaining);
            return ESP_FAIL;
        }
        err = esp_ota_write(handle, buf, (size_t)r);
        if (err != ESP_OK) {
            free(buf);
            esp_ota_abort(handle);
            ESP_LOGE(TAG, "OTA write failed: %s", esp_err_to_name(err));
            return ESP_FAIL;
        }
        remaining -= (size_t)r;
    }
    free(buf);
    err = esp_ota_end(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end: %s", esp_err_to_name(err));
        return send_err(req, esp_err_to_name(err));
    }
    esp_app_desc_t desc;
    if (esp_ota_get_partition_description(update, &desc) != ESP_OK ||
        strncmp(desc.project_name, esp_app_get_description()->project_name, sizeof(desc.project_name)))
        return send_err(req, "固件项目不匹配，未切换启动分区");
    err = esp_ota_set_boot_partition(update);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set boot partition: %s", esp_err_to_name(err));
        return send_err(req, esp_err_to_name(err));
    }
    ESP_LOGI(TAG, "OTA OK -> boot partition '%s'; restarting...", update->label);
    send_ok(req);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
}

static esp_err_t api_ota_post(httpd_req_t *req)
{
    if (!psu_maintenance_begin(MAINT_OTA)) return send_err(req, "请先进入待机");
    esp_err_t e = receive_ota(req);
    psu_maintenance_end();
    return e;
}

/* ---------------- countdown ---------------- */

static esp_err_t api_countdown_post(httpd_req_t *req)
{
    char buf[256];
    if (read_body(req, buf, sizeof(buf)) < 0) return send_err(req, "bad body");
    cJSON *j = cJSON_Parse(buf);
    if (!j) return send_err(req, "bad json");
    int sec = jint(j, "seconds", 0);
    cJSON_Delete(j);
    if (sec <= 0) {
        sched_countdown_cancel();
        return send_ok(req);
    }
    sched_countdown_set((uint32_t)sec);
    return send_ok(req);
}

static esp_err_t api_countdown_delete(httpd_req_t *req)
{
    sched_countdown_cancel();
    return send_ok(req);
}

static esp_err_t api_view(httpd_req_t *req)
{
    char body[160];
    if (read_body(req, body, sizeof body) < 0) return send_err(req, "参数无效");
    cJSON *j = cJSON_Parse(body), *a = cJSON_GetObjectItem(j, "pages");
    bool ok = false;
    if (a) {
        page_order_t order;
        ok = cJSON_IsArray(a) && cJSON_GetArraySize(a) == PAGE_COUNT;
        for (int i = 0; i < PAGE_COUNT && ok; i++) {
            cJSON *v = cJSON_GetArrayItem(a, i);
            ok = cJSON_IsNumber(v) && v->valueint == v->valuedouble && v->valueint >= 0 &&
                 v->valueint < PAGE_COUNT;
            if (ok) order.ids[i] = v->valueint;
        }
        ok = ok && page_order_save(order);
    } else {
        double page = jnum(j, "page", -1), light = jnum(j, "brightness", -1);
        ok = (page >= 0 || light >= 0) && page >= -1 && page < PAGE_COUNT && light >= -1 && light <= 100 &&
             floor(page) == page && floor(light) == light;
        if (ok) ui_preview(light, page);
    }
    cJSON_Delete(j);
    return ok ? send_ok(req) : send_err(req, "显示参数无效或保存失败");
}
static esp_err_t api_connect(httpd_req_t *req)
{
    char body[256];
    if (read_body(req, body, sizeof body) < 0) return send_err(req, "无效的连接请求");
    if (psu_maintenance()) return send_err(req, "系统维护中，请稍后连接");
    cJSON *j = cJSON_Parse(body);
    if (!j) return send_err(req, "无效的连接请求");
    const char *err = wifi_mgr_connect(jstr(j, "ssid", NULL));
    cJSON_Delete(j);
    return err ? send_err(req, err) : send_ok(req);
}

static esp_err_t api_networks(httpd_req_t *req)
{
    char body[32];
    if (req->method == HTTP_POST && req->content_len && read_body(req, body, sizeof body) < 0)
        return send_err(req, "无效的扫描请求");
    wifi_choice_t choices[WIFI_CHOICES];
    int n = wifi_mgr_scan(req->method == HTTP_POST, choices);
    if (n == -1) return send_err(req, "无线模块正忙，请稍后重试");
    cJSON *r = cJSON_CreateObject(), *list = cJSON_AddArrayToObject(r, "networks");
    cJSON_AddBoolToObject(r, "busy", n == -2);
    for (int i = 0; i < n; i++) {
        cJSON *a = cJSON_CreateObject();
        cJSON_AddStringToObject(a, "name", choices[i].name);
        cJSON_AddNumberToObject(a, "signal", choices[i].signal);
        cJSON_AddBoolToObject(a, "locked", choices[i].locked);
        cJSON_AddItemToArray(list, a);
    }
    return send_json(req, r);
}

// Redirect plain HTTP connectivity probes only when they arrive at our own softAP.
static bool on_ap(httpd_req_t *req)
{
    struct sockaddr_storage local = {0};
    socklen_t len = sizeof local;
    if (getsockname(httpd_req_to_sockfd(req), (struct sockaddr *)&local, &len) != 0) return false;
    if (local.ss_family == AF_INET)
        return ((struct sockaddr_in *)&local)->sin_addr.s_addr == inet_addr(AP_ADDRESS);
#if CONFIG_LWIP_IPV6
    if (local.ss_family == AF_INET6) {
        const uint8_t *a = ((struct sockaddr_in6 *)&local)->sin6_addr.s6_addr;
        return a[10] == 255 && a[11] == 255 && a[12] == 192 && a[13] == 168 && a[14] == 4 && a[15] == 1;
    }
#endif
    return false;
}
static esp_err_t missing(httpd_req_t *req, httpd_err_code_t code)
{
    if (req->method != HTTP_GET || !strncmp(req->uri, "/api/", 5) || !on_ap(req))
        return httpd_resp_send_404(req);
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", AP_PORTAL);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_sendstr(req, "<a href='" AP_PORTAL "'>Open PowerDeck</a>");
}
typedef esp_err_t (*route_t)(httpd_req_t *);
static esp_err_t dispatch(httpd_req_t *req)
{
    route_t handler = (route_t)req->user_ctx;
    char host[80] = {0};
    httpd_req_get_hdr_value_str(req, "Host", host, sizeof host);
    char *port = strchr(host, ':');
    if (port) *port = 0;
    wifi_status_t ws;
    wifi_mgr_get_status(&ws);
    if (!*host || (strcmp(host, ws.ap_ip) && strcmp(host, ws.sta_ip)))
        return missing(req, HTTPD_404_NOT_FOUND);
    if (handler == api_asset || handler == api_index) return handler(req);
    if (req->method != HTTP_GET) {
        char marker[4];
        if (httpd_req_get_hdr_value_str(req, "X-PowerDeck", marker, sizeof marker) != ESP_OK ||
            strcmp(marker, "1"))
            return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "PowerDeck request required");
    }
    if (handler != access_login && !access_allowed(req)) {
        httpd_resp_set_status(req, "401 Unauthorized");
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"请重新登录\"}");
        return ESP_FAIL;
    }
    return handler(req);
}

/* ---------------- registration ---------------- */

static esp_err_t reg(const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *))
{
    httpd_uri_t u = {
        .uri = uri,
        .method = method,
        .handler = dispatch,
        .user_ctx = (void *)handler,
    };
    return httpd_register_uri_handler(s_server, &u);
}

esp_err_t web_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    boot_id = esp_random();
    cfg.stack_size = 10240;
    cfg.send_wait_timeout = 10;
    if (!access_init()) {
        ESP_LOGE(TAG, "Admin settings unavailable, HTTP disabled");
        return ESP_FAIL;
    }
    cfg.max_uri_handlers = 48;
    cfg.max_open_sockets = 5;
    cfg.lru_purge_enable = true;
    esp_err_t err = httpd_start(&s_server, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(err));
        return err;
    }

    httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, missing);
    reg("/api/login", HTTP_POST, access_login);
    reg("/api/logout", HTTP_POST, access_logout);
    reg("/api/password", HTTP_POST, access_update);
    reg("/api/connect", HTTP_POST, api_connect);
    reg("/api/scan", HTTP_POST, api_networks);
    reg("/api/scan", HTTP_GET, api_networks);
    reg("/api/view", HTTP_POST, api_view);
    reg("/", HTTP_GET, api_index);
    reg("/style.css", HTTP_GET, api_asset);
    reg("/app.js", HTTP_GET, api_asset);
    reg("/samples.js", HTTP_GET, api_asset);
    reg("/saver.js", HTTP_GET, api_asset);
    reg("/api/screen", HTTP_GET, api_screen);
    reg("/api/trend", HTTP_GET, api_trend);
    reg("/api/deck", HTTP_GET, api_deck_get);
    reg("/api/deck", HTTP_POST, api_deck_post);
    reg("/api/status", HTTP_GET, api_status);
    reg("/api/events", HTTP_GET, api_events);
    reg("/api/events/clear", HTTP_POST, api_clear_events);
    reg("/api/settings", HTTP_GET, api_settings_get);
    reg("/api/settings", HTTP_POST, api_settings_post);
    reg("/api/power", HTTP_POST, api_power);
    reg("/api/clear_faults", HTTP_POST, api_clear_faults);
    reg("/api/fan", HTTP_POST, api_fan);
    reg("/api/cooling", HTTP_POST, api_cooling);
    reg("/api/reboot", HTTP_POST, api_reboot);
    reg("/api/factory-reset", HTTP_POST, api_factory_reset);
    reg("/api/tasks", HTTP_GET, api_tasks_get);
    reg("/api/tasks/period/add", HTTP_POST, api_period_add);
    reg("/api/tasks/period/delete", HTTP_POST, api_period_delete);
    reg("/api/tasks/period/toggle", HTTP_POST, api_period_toggle);
    reg("/api/tasks/condition/add", HTTP_POST, api_cond_add);
    reg("/api/tasks/condition/delete", HTTP_POST, api_cond_delete);
    reg("/api/tasks/condition/toggle", HTTP_POST, api_cond_toggle);
    reg("/api/tasks/clear", HTTP_POST, api_tasks_clear);
    reg("/api/countdown", HTTP_POST, api_countdown_post);
    reg("/api/countdown", HTTP_DELETE, api_countdown_delete);
    reg("/api/cal", HTTP_GET, api_cal_get);
    reg("/api/cal", HTTP_POST, api_cal_post);
    reg("/api/ota", HTTP_POST, api_ota_post);

    ESP_LOGI(TAG, "HTTP server started");
    return ESP_OK;
}
