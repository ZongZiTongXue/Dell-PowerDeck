#include "wifi_mgr.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include "portal.h"
#include "esp_timer.h"
#include "lwip/inet.h"
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "settings.h"
#include "pmbus.h"
#include "nvs.h"
#include "wifi_candidates.h"
#include "events.h"

static const char *TAG = "wifi";

static bool s_started, s_temporary_ap;
static atomic_bool s_sta_connected, s_synced;
static char s_name[33], s_sta_name[33], s_device_id[33], s_mac[13];
static esp_timer_handle_t retry_timer;

static char s_sta_ip[16];
static esp_netif_t *s_sta_netif;
static esp_netif_t *s_ap_netif;
static bool s_have_sta;
static bool s_have_ap, s_auto_ap, portal_started;
static atomic_bool s_ap_active;

static void select_fallback_ap(bool enable)
{
    if (!s_auto_ap) return;
    wifi_mode_t current, desired = enable ? WIFI_MODE_APSTA : WIFI_MODE_STA;
    if (esp_wifi_get_mode(&current) == ESP_OK && current != desired) {
        esp_err_t err = esp_wifi_set_mode(desired);
        if (err != ESP_OK) ESP_LOGW(TAG, "fallback AP mode: %s", esp_err_to_name(err));
    }
}
static bool s_sntp_started;
static esp_timer_handle_t clock_timer;
static const char *const clock_hosts[] = {"ntp.aliyun.com", "ntp.tencent.com", "ntp1.aliyun.com"};
static unsigned clock_attempt;
ESP_EVENT_DEFINE_BASE(DECK_TIME_RETRY);
static int s_retry;

const char *wifi_mgr_ssid(void)
{
    return s_name;
}
const char *wifi_mgr_id(void)
{
    return s_device_id;
}
bool wifi_mgr_clock_ready(void)
{
    // SNTP disciplines the system clock. Link loss does not reset that clock.
    return s_synced;
}
static void synced(struct timeval *tv)
{
    s_synced = tv->tv_sec >= 1704067200;
}
// Only the default event loop talks to the scan driver. HTTP only reads a snapshot.
ESP_EVENT_DEFINE_BASE(DECK_RADIO);
enum { MANUAL_SCAN, RADIO_TIMEOUT, MANUAL_CONNECT };
static saved_wifi_t saved[SAVED_WIFI_MAX];
static wifi_candidates_t candidates;
static bool scanning, connecting, sta_ready, second_pass;
static int64_t deadline;
static portMUX_TYPE snapshot_lock = portMUX_INITIALIZER_UNLOCKED;
static wifi_choice_t snapshot[WIFI_CHOICES], pending[WIFI_CHOICES];
static int available = -1;
static atomic_bool requested;

// A single staged request is owned by HTTP until posted, then by the event loop.
// The callback never waits for NVS and never blocks the power control task.
static struct {
    saved_wifi_t profiles[SAVED_WIFI_MAX];
    int pick;
    bool auto_ap;
} staged;
static atomic_bool switching;
static enum { SWITCH_IDLE, SWITCH_ACK, SWITCH_DRAIN, SWITCH_STA } phase;
static int active_slot = -1;
static bool associated, handoff, close_ap_pending, timeout_drain;
static char trying[33];
static wifi_issue_t issues[SAVED_WIFI_MAX];
static int64_t logged_at[SAVED_WIFI_MAX];

unsigned wifi_mgr_issues(wifi_issue_t *out, unsigned cap, char target[33])
{
    unsigned n = 0;
    taskENTER_CRITICAL(&snapshot_lock);
    memcpy(target, trying, sizeof trying);
    for (unsigned i = 0; i < SAVED_WIFI_MAX && n < cap; ++i)
        if (*issues[i].ssid) out[n++] = issues[i];
    taskEXIT_CRITICAL(&snapshot_lock);
    return n;
}

static void report_failure(int slot, unsigned reason)
{
    if (slot < 0 || slot >= SAVED_WIFI_MAX) return;
    int64_t now = esp_timer_get_time();
    int index = 0;
    for (int i = 0; i < SAVED_WIFI_MAX; ++i) {
        if (!strcmp(issues[i].ssid, saved[slot].ssid)) { index = i; break; }
        if (logged_at[i] < logged_at[index]) index = i;
    }
    // Bound flash writes during repeated failed scans. The UI always has the latest result.
    bool log = !*issues[index].ssid || strcmp(issues[index].ssid, saved[slot].ssid) ||
               now - logged_at[index] >= 900000000LL ||
               (issues[index].reason != reason && now - logged_at[index] >= 60000000LL);
    taskENTER_CRITICAL(&snapshot_lock);
    memcpy(issues[index].ssid, saved[slot].ssid, sizeof issues[index].ssid);
    issues[index].reason = reason;
    trying[0] = 0;
    taskEXIT_CRITICAL(&snapshot_lock);
    if (log) {
        logged_at[index] = now;
        events_add((event_t){.kind = EV_WIFI_FAILED, .id = reason, .metric = slot + 1});
    }
}

static void station_offline(void)
{
    connecting = associated = false;
    taskENTER_CRITICAL(&snapshot_lock);
    s_sta_connected = false;
    s_sta_ip[0] = trying[0] = 0;
    taskEXIT_CRITICAL(&snapshot_lock);
}

const char *wifi_mgr_connect(const char *ssid)
{
    if (!s_started || !ssid || !*ssid) return "请先选择已保存的 Wi-Fi";
    if (atomic_exchange(&switching, true)) return "正在切换网络，请稍候";
    if (!settings_lock()) {
        switching = false;
        return "设备忙，请重试";
    }
    const app_settings_t *cfg = settings_get();
    staged.pick = -1;
    staged.auto_ap = cfg->ap_enabled && !cfg->keep_ap && !s_temporary_ap && s_have_ap;
    for (int i = 0; i < SAVED_WIFI_MAX; ++i) {
        staged.profiles[i] = *router_at(cfg, i);
        if (!strcmp(staged.profiles[i].ssid, ssid)) staged.pick = i;
    }
    settings_unlock();
    if (staged.pick >= 0 && esp_event_post(DECK_RADIO, MANUAL_CONNECT, NULL, 0, 0) == ESP_OK) return NULL;
    const char *error = staged.pick < 0 ? "请先保存这个 Wi-Fi" : "无线服务忙，请稍后重试";
    memset(&staged, 0, sizeof staged);
    switching = false;
    return error;
}

static void retry(void *arg)
{
    if (esp_event_post(DECK_RADIO, RADIO_TIMEOUT, NULL, 0, 0) != ESP_OK)
        esp_timer_start_once(retry_timer, 200000);
}

static void arm_radio(int ms)
{
    esp_timer_stop(retry_timer);
    deadline = ms ? esp_timer_get_time() + ms * 1000LL : 0;
    if (ms) esp_timer_start_once(retry_timer, ms * 1000LL);
}

static void try_next(void)
{
    if (!s_have_sta || s_sta_connected || connecting || scanning) return;
    int i;
    while ((i = candidate_next(&candidates, saved)) >= 0) {
        wifi_config_t sc = {0};
        memcpy(sc.sta.ssid, saved[i].ssid, strnlen(saved[i].ssid, sizeof sc.sta.ssid));
        strlcpy((char *)sc.sta.password, saved[i].pass, sizeof sc.sta.password);
        sc.sta.threshold.authmode = *saved[i].pass ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        sc.sta.pmf_cfg.capable = true;
        sc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        sc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
        esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &sc);
        if (err == ESP_OK) err = esp_wifi_connect();
        if (err != ESP_OK) {
            report_failure(i, NET_DRIVER);
            ESP_LOGW(TAG, "STA slot %d: %s", i + 1, esp_err_to_name(err));
            continue;
        }
        ESP_LOGI(TAG, "STA trying saved slot %d", i + 1);
        taskENTER_CRITICAL(&snapshot_lock);
        memcpy(s_sta_name, saved[i].ssid, sizeof s_sta_name);
        memcpy(trying, saved[i].ssid, sizeof trying);
        taskEXIT_CRITICAL(&snapshot_lock);
        active_slot = i;
        associated = false;
        connecting = true;
        arm_radio(15000); // Also bound the wait for DHCP.
        return;
    }
    select_fallback_ap(true);
    ++s_retry;
    arm_radio(s_retry <= 3 ? 3000 : s_retry <= 6 ? 15000 : 60000);
}

static void finish_scan(int count)
{
    scanning = second_pass = false;
    arm_radio(0);
    taskENTER_CRITICAL(&snapshot_lock);
    available = count;
    if (count > 0) memcpy(snapshot, pending, count * sizeof *pending);
    requested = false;
    taskEXIT_CRITICAL(&snapshot_lock);
    if (!s_have_sta) {
        if (esp_wifi_set_mode(WIFI_MODE_AP) == ESP_OK) sta_ready = false;
    } else if (s_sta_connected && close_ap_pending) arm_radio(1500);
    else try_next();
}

static void begin_scan(void)
{
    if (scanning || connecting) return;
    if (!sta_ready) {
        if (!s_have_sta && esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK) {
            finish_scan(-1);
            return;
        }
        arm_radio(3000); // Wait for WIFI_EVENT_STA_START before scanning.
        return;
    }
    // A save-only edit leaves a healthy link alone. On the next reconnection
    // round, drop deleted profiles and use any corrected passwords.
    if (s_have_sta && !s_sta_connected && !second_pass) {
        if (!settings_try_lock()) { arm_radio(200); return; }
        const app_settings_t *cfg = settings_get();
        for (unsigned i = 0; i < SAVED_WIFI_MAX; ++i) saved[i] = *router_at(cfg, i);
        settings_unlock();
    }
    candidates = (wifi_candidates_t){0};
    wifi_scan_config_t params = WIFI_SCAN_PARAMS_DEFAULT_CONFIG();
    params.show_hidden = true;
    params.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    if (second_pass) {
        params.scan_type = WIFI_SCAN_TYPE_PASSIVE;
        params.scan_time.passive = 220;
    }
    esp_err_t err = esp_wifi_scan_start(&params, false);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan start: %s", esp_err_to_name(err));
        if (!second_pass) {
            second_pass = true;
            arm_radio(500);
        } else finish_scan(-1);
        return;
    }
    scanning = true;
    arm_radio(8000);
}

static void scan_done(bool ok)
{
    if (!scanning) return;
    scanning = false;
    uint16_t n = 0;
    int count = 0;
    ok = ok && esp_wifi_scan_get_ap_num(&n) == ESP_OK;
    for (unsigned i = 0; ok && i < n; ++i) {
        wifi_ap_record_t ap;
        ok = esp_wifi_scan_get_ap_record(&ap) == ESP_OK;
        if (!ok || !*ap.ssid) continue;
        ap.ssid[32] = 0;
        const char *name = (const char *)ap.ssid;
        bool locked = ap.authmode != WIFI_AUTH_OPEN;
        candidate_seen(&candidates, saved, name, ap.rssi, locked);
        // IDF returns APs in descending RSSI. Deduplicate before applying the display cap.
        int j = 0;
        while (j < count && strcmp(pending[j].name, name)) ++j;
        if (j != count || count == WIFI_CHOICES) continue;
        strlcpy(pending[count].name, name, sizeof pending[count].name);
        pending[count].signal = ap.rssi;
        pending[count++].locked = locked;
    }
    esp_wifi_clear_ap_list();
    ESP_LOGI(TAG, "%s scan: status=%d APs=%u names=%d", second_pass ? "passive" : "active", ok, (unsigned)n, count);
    if ((!ok || !count) && !second_pass) {
        second_pass = true;
        begin_scan();
    } else finish_scan(ok ? count : -1);
}

static void finish_switch(void)
{
    phase = SWITCH_IDLE;
    memset(&staged, 0, sizeof staged);
    switching = false;
}

static void switch_step(void)
{
    if (phase == SWITCH_ACK) {
        // Let the HTTP reply reach the old interface before disconnecting it.
        phase = SWITCH_DRAIN;
        if (scanning) {
            esp_wifi_scan_stop();
            esp_wifi_clear_ap_list();
            scanning = second_pass = false;
        }
        taskENTER_CRITICAL(&snapshot_lock);
        if (requested) available = -1;
        requested = false;
        taskEXIT_CRITICAL(&snapshot_lock);
        candidates = (wifi_candidates_t){0};
        // A failed manual switch should try the previous working network next.
        for (int i = 0; s_sta_connected && i < SAVED_WIFI_MAX; ++i)
            if (!strcmp(staged.profiles[i].ssid, s_sta_name)) candidates.best[i] = -2;
        candidates.best[staged.pick] = -1;
        if (sta_ready && (s_sta_connected || connecting || associated)) esp_wifi_disconnect();
        station_offline();
        active_slot = -1;
        memcpy(saved, staged.profiles, sizeof saved);
        s_have_sta = true;
        s_auto_ap = staged.auto_ap;
        handoff = s_auto_ap && s_ap_active;
        timeout_drain = false;
        s_retry = 0;
        arm_radio(300); // Drain old disconnect/scan events, including same-SSID reconnects.
        return;
    }
    if (!sta_ready) {
        if (phase != SWITCH_STA && esp_wifi_set_mode(s_have_ap ? WIFI_MODE_APSTA : WIFI_MODE_STA) == ESP_OK) {
            phase = SWITCH_STA;
            arm_radio(3000);
            return;
        }
        report_failure(staged.pick, NET_DRIVER);
        select_fallback_ap(true);
        finish_switch();
        arm_radio(3000);
        return;
    }
    finish_switch();
    try_next();
}

static void radio_event(int id)
{
    if (id == MANUAL_CONNECT) {
        phase = SWITCH_ACK;
        close_ap_pending = false;
        arm_radio(600);
        return;
    }
    if (id == MANUAL_SCAN) {
        if (phase != SWITCH_IDLE || timeout_drain) return;
        if (!requested || scanning) return;
        if (connecting) {
            // A user scan can interrupt an unsuccessful attempt, never a working link.
            if (esp_wifi_disconnect() == ESP_OK) { arm_radio(1200); return; }
            connecting = false;
        }
        begin_scan();
    } else if (deadline) {
        int64_t remaining = deadline - esp_timer_get_time();
        if (remaining > 0) {
            // An old timeout may already be queued when a new attempt starts.
            if (!esp_timer_is_active(retry_timer)) esp_timer_start_once(retry_timer, remaining);
            return;
        }
        if (phase != SWITCH_IDLE) {
            switch_step();
        } else if (timeout_drain) {
            timeout_drain = false;
            if (requested) begin_scan();
            else try_next();
        } else if (close_ap_pending && s_sta_connected && !scanning) {
            close_ap_pending = false;
            select_fallback_ap(false);
        } else if (scanning) {
            esp_wifi_scan_stop();
            esp_wifi_clear_ap_list();
            finish_scan(-1);
        } else if (connecting) {
            ESP_LOGW(TAG, "STA association or DHCP timed out");
            if (!requested) report_failure(active_slot, associated ? NET_DHCP : NET_TIMEOUT);
            timeout_drain = true;
            select_fallback_ap(true);
            station_offline();
            esp_wifi_disconnect();
            arm_radio(500);
        } else if (!sta_ready) finish_scan(-1);
        else if (requested || second_pass || !s_sta_connected) begin_scan();
    }
}

static void clock_timeout(void *arg)
{
    // Switch servers on the event loop, never block the shared timer task.
    if (!s_synced && s_sta_connected) esp_event_post(DECK_TIME_RETRY, 0, NULL, 0, 0);
}

static void start_sntp(void)
{
    const char *host = clock_hosts[clock_attempt % (sizeof clock_hosts / sizeof *clock_hosts)];
    esp_err_t err;
    if (s_sntp_started) {
        esp_sntp_setservername(0, host);
        err = esp_netif_sntp_start();
    } else {
        esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(host);
        cfg.sync_cb = synced;
        err = esp_netif_sntp_init(&cfg);
        s_sntp_started = err == ESP_OK;
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "SNTP %s: %s", host, esp_err_to_name(err));
    else ESP_LOGI(TAG, "SNTP started (%s)", host);
    if (clock_timer && !s_synced) {
        esp_timer_stop(clock_timer);
        esp_timer_start_once(clock_timer, clock_attempt < 3 ? 12000000 : 60000000);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == DECK_RADIO) {
        radio_event(id);
    } else if (base == DECK_TIME_RETRY) {
        if (s_sta_connected && !s_synced) {
            ++clock_attempt;
            start_sntp();
        }
    } else if (phase != SWITCH_IDLE && base == IP_EVENT) {
        return; // Queued IP events must not complete a new attempt.
    } else if (base == WIFI_EVENT) {
        if (phase != SWITCH_IDLE && (id == WIFI_EVENT_SCAN_DONE || id == WIFI_EVENT_STA_DISCONNECTED ||
                                     id == WIFI_EVENT_STA_CONNECTED)) return;
        switch (id) {
        case WIFI_EVENT_SCAN_DONE:
            scan_done(((wifi_event_sta_scan_done_t *)data)->status == 0);
            break;
        case WIFI_EVENT_STA_START:
            sta_ready = true;
            if (phase == SWITCH_STA) switch_step();
            else if (phase == SWITCH_IDLE && (s_have_sta || requested)) begin_scan();
            break;
        case WIFI_EVENT_STA_STOP:
            sta_ready = false;
            break;
        case WIFI_EVENT_STA_CONNECTED:
            associated = true;
            break;
        case WIFI_EVENT_STA_DISCONNECTED: {
            timeout_drain = false;
            close_ap_pending = false;
            bool was_online = s_sta_connected;
            const wifi_event_sta_disconnected_t *ev = data;
            if (ev->ssid_len && (ev->ssid_len > 32 || strlen(s_sta_name) != ev->ssid_len ||
                                  memcmp(ev->ssid, s_sta_name, ev->ssid_len))) break;
            if ((was_online || connecting) && !requested) report_failure(active_slot, ev->reason);
            station_offline();
            if (!s_have_sta) break;
            ESP_LOGW(TAG, "STA disconnected, reason=%u", (unsigned)((wifi_event_sta_disconnected_t *)data)->reason);
            if (was_online) select_fallback_ap(true);
            if (scanning) break;
            if (requested || was_online) begin_scan();
            else try_next();
            break;
        }
        case WIFI_EVENT_AP_STOP:
            s_ap_active = false;
            break;
        case WIFI_EVENT_AP_START:
            s_ap_active = true;
            if (!portal_started) {
                portal_start();
                portal_started = true;
            }
            ESP_LOGI(TAG, "AP started");
            break;
        case WIFI_EVENT_AP_STACONNECTED: {
            wifi_event_ap_staconnected_t *ev = (wifi_event_ap_staconnected_t *)data;
            ESP_LOGI(TAG, "AP client joined " MACSTR " aid=%d", MAC2STR(ev->mac), (int)ev->aid);
            break;
        }
        case WIFI_EVENT_AP_STADISCONNECTED: {
            wifi_event_ap_stadisconnected_t *ev = (wifi_event_ap_stadisconnected_t *)data;
            ESP_LOGI(TAG, "AP client left " MACSTR " aid=%d", MAC2STR(ev->mac), (int)ev->aid);
            break;
        }
        default:
            break;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        if (!s_sta_connected) return; // A delayed lost-IP event can outlive a disconnect.
        close_ap_pending = false;
        report_failure(active_slot, NET_DHCP);
        station_offline();
        select_fallback_ap(true);
        if (!scanning) {
            candidates.tried = (1u << SAVED_WIFI_MAX) - 1;
            esp_wifi_disconnect();
            arm_radio(500);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        if (!associated || (!connecting && !s_sta_connected)) return;
        char ip[16] = {0};
        esp_ip4addr_ntoa(&ev->ip_info.ip, ip, sizeof ip);
        taskENTER_CRITICAL(&snapshot_lock);
        memcpy(s_sta_ip, ip, sizeof ip);
        s_sta_connected = true;
        trying[0] = 0;
        for (unsigned i = 0; i < SAVED_WIFI_MAX; ++i) {
            if (!strcmp(issues[i].ssid, s_sta_name)) {
                issues[i] = (wifi_issue_t){0};
                logged_at[i] = 0;
            }
        }
        taskEXIT_CRITICAL(&snapshot_lock);
        connecting = false;
        if (!scanning) {
            arm_radio(0);
            if (requested) begin_scan();
        }
        // A browser on the provisioning AP needs a chance to read the new IP.
        if (handoff && s_ap_active && s_auto_ap) {
            close_ap_pending = true;
            if (!scanning) arm_radio(8000);
        } else if (!close_ap_pending) select_fallback_ap(false);
        else if (!scanning) arm_radio(1500);
        handoff = false;
        s_retry = 0;
        clock_attempt = 0;
        ESP_LOGI(TAG, "STA got IP " IPSTR "  open http://%s/", IP2STR(&ev->ip_info.ip), s_sta_ip);
        start_sntp();
    }
}

float wifi_mgr_rssi(void)
{
    int rssi;
    if (!s_sta_connected || esp_wifi_sta_get_rssi(&rssi) != ESP_OK) return NAN;
    return (float)rssi;
}

float wifi_mgr_tx_limit_dbm(void)
{
    int8_t limit;
    if (!s_started || esp_wifi_get_max_tx_power(&limit) != ESP_OK) return NAN;
    return limit / 4.0f;
}

// Bind once to the first readable PSU. Keep the panel ID across network and settings resets.
static void load_identity(void)
{
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP));
    for (int i = 0; i < 6; ++i) snprintf(s_mac + 2 * i, 3, "%02X", mac[i]);
    nvs_handle_t h;
    bool opened = nvs_open("pd_identity", NVS_READWRITE, &h) == ESP_OK;
    size_t size = sizeof s_device_id;
    if (opened && nvs_get_str(h, "uuid", s_device_id, &size) == ESP_OK && size > 6 &&
        !strcmp(s_device_id + size - 5, s_mac + 8)) {
        nvs_close(h);
        return;
    }
    pmbus_data_t pm;
    pmbus_snapshot(&pm);
    bool identified = panel_id(s_device_id, pm.online ? pm.mfr_model : "", s_mac);
    if (identified && (!opened || nvs_set_str(h, "uuid", s_device_id) != ESP_OK || nvs_commit(h) != ESP_OK))
        ESP_LOGW(TAG, "Could not persist panel ID");
    if (opened) nvs_close(h);
}

void wifi_mgr_configured_name(char name[33])
{
    panel_ssid(name, settings_get()->ap_ssid, deck_get().suffix_len, s_device_id, s_mac);
}

void wifi_mgr_start(bool temporary_ap)
{
    app_settings_t *cfg = settings_get();
    s_temporary_ap = temporary_ap;
    wifi_plan_t plan = wifi_boot_plan(cfg, temporary_ap);
    s_have_ap = plan.hotspot || plan.fallback;
    load_identity();
    wifi_mgr_configured_name(s_name);
    s_have_sta = plan.station;
    s_auto_ap = plan.fallback;
    if (!s_have_ap && !s_have_sta) {
        ESP_LOGW(TAG, "WiFi disabled in settings (AP and STA both off)");
        return;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_netif_init: %s", esp_err_to_name(err));
        return;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(err));
        return;
    }

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    // The application already owns the Wi-Fi configuration in its resettable NVS namespace.
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    esp_timer_create_args_t args = {.callback = retry, .name = "wifi-retry"};
    ESP_ERROR_CHECK(esp_timer_create(&args, &retry_timer));
    ESP_ERROR_CHECK(esp_event_handler_register(DECK_RADIO, ESP_EVENT_ANY_ID, wifi_event_handler, NULL));
    { // An AP-only boot can acquire its first router without a restart.
        esp_timer_create_args_t clock_args = {.callback = clock_timeout, .name = "clock-retry"};
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_event_handler_register(DECK_TIME_RETRY, 0, wifi_event_handler, NULL));
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_create(&clock_args, &clock_timer));
    }
    // Register IDF's netif handlers first, so STA is ready before our startup scan.
    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (s_have_ap) s_ap_netif = esp_netif_create_default_wifi_ap();
    ESP_ERROR_CHECK(
        esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(
        esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL));

    ESP_ERROR_CHECK(
        esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_LOST_IP, wifi_event_handler, NULL, NULL));

    wifi_mode_t mode = WIFI_MODE_NULL;
    if (s_have_ap && s_have_sta) {
        mode = WIFI_MODE_APSTA;
    } else if (s_have_ap) {
        mode = WIFI_MODE_AP;
    } else {
        mode = WIFI_MODE_STA;
    }
    ESP_ERROR_CHECK(esp_wifi_set_mode(mode));

    if (s_have_sta) {
        for (unsigned i = 0; i < SAVED_WIFI_MAX; i++) saved[i] = *router_at(cfg, i);
        strlcpy(s_sta_name, saved[0].ssid, sizeof s_sta_name);
    }
    if (s_have_ap) {
        esp_netif_dns_info_t dns = {0};
        dns.ip.type = ESP_IPADDR_TYPE_V4;
        dns.ip.u_addr.ip4.addr = inet_addr(AP_ADDRESS);
        uint8_t offer = 2;
        esp_netif_dhcps_stop(s_ap_netif);
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_dhcps_option(
            s_ap_netif, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof offer));
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_set_dns_info(s_ap_netif, ESP_NETIF_DNS_MAIN, &dns));
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_dhcps_start(s_ap_netif));
        wifi_config_t ac;
        memset(&ac, 0, sizeof(ac));
        memcpy(ac.ap.ssid, s_name, strnlen(s_name, sizeof(ac.ap.ssid)));
        ac.ap.ssid_len = (uint8_t)strlen(s_name);
        strlcpy((char *)ac.ap.password, cfg->ap_pass, sizeof(ac.ap.password));
        ac.ap.channel = 1;
        ac.ap.max_connection = 4;
        ac.ap.authmode = (strlen(cfg->ap_pass) >= 8) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        ac.ap.pmf_cfg.required = false;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ac));
        ESP_LOGI(TAG, "AP configured: ssid='%s' auth=%s", s_name,
                 ac.ap.authmode == WIFI_AUTH_OPEN ? "OPEN" : "WPA2");
    }

    // Stage AP credentials in RAM without advertising during initial STA discovery.
    if (plan.fallback) {
        mode = WIFI_MODE_STA;
        ESP_ERROR_CHECK(esp_wifi_set_mode(mode));
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    s_started = true;
    if (s_have_sta) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_ps(WIFI_PS_MIN_MODEM));
    // Both interfaces share the same radio. The driver takes quarter-dBm units.
    int8_t limit = (int8_t)(4 * (temporary_ap ? 20 : deck_get().tx_dbm));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_max_tx_power(limit));
    ESP_LOGI(TAG, "WiFi started, mode=%d", (int)mode);
}

void wifi_mgr_get_status(wifi_status_t *out)
{
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->started = s_started;
    out->temporary_ap = s_temporary_ap;
    taskENTER_CRITICAL(&snapshot_lock);
    out->sta_connected = s_sta_connected;
    memcpy(out->sta_ssid, s_sta_name, sizeof out->sta_ssid);
    if (out->sta_connected) memcpy(out->sta_ip, s_sta_ip, sizeof out->sta_ip);
    taskEXIT_CRITICAL(&snapshot_lock);
    if (s_ap_netif && s_ap_active) {
        esp_netif_ip_info_t info;
        if (esp_netif_get_ip_info(s_ap_netif, &info) == ESP_OK) {
            esp_ip4addr_ntoa(&info.ip, out->ap_ip, sizeof(out->ap_ip));
        }
    }
}

int wifi_mgr_scan(bool start, wifi_choice_t *choices)
{
    if (!s_started || switching) return -1;
    if (start && !atomic_exchange(&requested, true)) {
        if (esp_event_post(DECK_RADIO, MANUAL_SCAN, NULL, 0, 0) != ESP_OK) {
            requested = false;
            return -1;
        }
        return -2;
    }
    taskENTER_CRITICAL(&snapshot_lock);
    int n = requested ? -2 : available;
    if (n > 0) memcpy(choices, snapshot, n * sizeof *choices);
    taskEXIT_CRITICAL(&snapshot_lock);
    return n;
}
