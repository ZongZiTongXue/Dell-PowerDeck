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
#include "esp_wifi.h"
#include "settings.h"

static const char *TAG = "wifi";

static bool s_started, s_temporary_ap;
static atomic_bool s_sta_connected, s_synced;
static char s_name[33], s_sta_name[33], s_device_id[13];
static esp_timer_handle_t retry_timer;
static atomic_int scan_state;
static int64_t scan_start;
static bool scan_only_sta;
static void retry(void *arg);
static char s_sta_ip[16];
static esp_netif_t *s_sta_netif;
static esp_netif_t *s_ap_netif;
static bool s_have_sta;
static bool s_have_ap, s_auto_ap;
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
    return s_sta_connected && s_synced;
}
static void synced(struct timeval *tv)
{
    s_synced = s_sta_connected && tv->tv_sec >= 1704067200;
}
static void retry(void *arg)
{
    if (s_have_sta && !s_sta_connected && scan_state != 1) esp_wifi_connect();
}
static void start_sntp(void)
{
    if (s_sntp_started) {
        esp_netif_sntp_start();
        return;
    }
    s_sntp_started = true;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    cfg.sync_cb = synced;
    esp_err_t err = esp_netif_sntp_init(&cfg);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "SNTP started (pool.ntp.org)");
    } else {
        ESP_LOGW(TAG, "SNTP init failed: %s", esp_err_to_name(err));
        s_sntp_started = false;
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT) {
        switch (id) {
        case WIFI_EVENT_SCAN_DONE:
            if (scan_state == 1) scan_state = ((wifi_event_sta_scan_done_t *)data)->status == 0 ? 2 : -1;
            if (s_have_sta && !s_sta_connected) esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_START:
            if (!s_have_sta) break;
            ESP_LOGI(TAG, "STA start -> connecting");
            esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_DISCONNECTED: {
            wifi_event_sta_disconnected_t *ev = (wifi_event_sta_disconnected_t *)data;
            s_sta_connected = false;
            s_synced = false;
            if (!s_have_sta) break;
            s_sta_ip[0] = '\0';
            select_fallback_ap(true);
            s_retry++;
            if (s_retry <= 3 || (s_retry % 20) == 0) {
                ESP_LOGW(TAG, "STA disconnected (reason %d, retry %d)", (int)ev->reason, s_retry);
            }
            if (retry_timer)
                esp_timer_start_once(retry_timer, s_retry <= 3 ? 3000000 : (s_retry <= 6 ? 15000000 : 60000000));
            else
                esp_wifi_connect();
            break;
        }
        case WIFI_EVENT_AP_STOP:
            s_ap_active = false;
            break;
        case WIFI_EVENT_AP_START:
            s_ap_active = true;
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
        s_sta_connected = s_synced = false;
        s_sta_ip[0] = '\0';
        select_fallback_ap(true);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        esp_ip4addr_ntoa(&ev->ip_info.ip, s_sta_ip, sizeof(s_sta_ip));
        s_sta_connected = true;
        select_fallback_ap(false);
        s_retry = 0;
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

void wifi_mgr_start(bool temporary_ap)
{
    app_settings_t *cfg = settings_get();
    s_temporary_ap = temporary_ap;
    s_have_ap = temporary_ap || cfg->ap_enabled;
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP));
    for (int i = 0; i < 6; i++)
        snprintf(s_device_id + 2 * i, 3, "%02X", mac[i]);
    if (s_have_ap) {
        strlcpy(s_name, *cfg->ap_ssid ? cfg->ap_ssid : "Dell-PowerDeck", sizeof s_name);
        unsigned tail = deck_get().suffix_len;
        if (tail && strlen(s_name) + 1 + tail <= 32) {
            strlcat(s_name, "_", sizeof s_name);
            strlcat(s_name, s_device_id + 12 - tail, sizeof s_name);
        }
    }
    s_have_sta = !temporary_ap && cfg->wifi_enabled && cfg->sta_ssid[0] != '\0';

    s_auto_ap = s_have_sta && s_have_ap && !cfg->keep_ap;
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
    if (s_have_sta) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_create(&args, &retry_timer));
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
        s_sta_netif = esp_netif_create_default_wifi_sta();
        wifi_config_t sc;
        memset(&sc, 0, sizeof(sc));
        // Keep the active name even if a different network is saved for the next boot.
        strlcpy(s_sta_name, cfg->sta_ssid, sizeof s_sta_name);
        memcpy(sc.sta.ssid, s_sta_name, strnlen(s_sta_name, sizeof(sc.sta.ssid)));
        strlcpy((char *)sc.sta.password, cfg->sta_pass, sizeof(sc.sta.password));
        sc.sta.threshold.authmode = cfg->sta_pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        sc.sta.pmf_cfg.required = false;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sc));
        ESP_LOGI(TAG, "STA configured: ssid='%s'", cfg->sta_ssid);
    }
    if (s_have_ap) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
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

    ESP_ERROR_CHECK(esp_wifi_start());
    s_started = true;
    if (s_have_sta) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_ps(WIFI_PS_MIN_MODEM));
    // Both interfaces share the same radio. The driver takes quarter-dBm units.
    int8_t limit = (int8_t)(4 * (temporary_ap ? 20 : deck_get().tx_dbm));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_max_tx_power(limit));
    if (s_have_ap) portal_start();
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
    out->sta_connected = s_sta_connected;
    strlcpy(out->sta_ssid, s_sta_name, sizeof out->sta_ssid);
    if (out->sta_connected) strlcpy(out->sta_ip, s_sta_ip, sizeof out->sta_ip);
    if (s_ap_netif && s_ap_active) {
        esp_netif_ip_info_t info;
        if (esp_netif_get_ip_info(s_ap_netif, &info) == ESP_OK) {
            esp_ip4addr_ntoa(&info.ip, out->ap_ip, sizeof(out->ap_ip));
        }
    }
}

// The HTTP task is the sole consumer. Scans run in the driver so power commands stay responsive.
int wifi_mgr_scan(bool start, wifi_choice_t *choices)
{
    if (!s_started) return -1;
    if (scan_state == 1 && esp_timer_get_time() - scan_start > 12000000) {
        esp_wifi_scan_stop();
        scan_state = -1;
    }
    if (start && scan_state != 1) {
        esp_wifi_clear_ap_list();
        if (!s_have_sta && !scan_only_sta) {
            if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK) return -1;
            scan_only_sta = true;
        }
        wifi_scan_config_t params = WIFI_SCAN_PARAMS_DEFAULT_CONFIG();
        params.show_hidden = true;
        params.scan_type = WIFI_SCAN_TYPE_ACTIVE;
        params.channel = 0;
        params.scan_time.active.min = 40;
        params.scan_time.active.max = 120;
        params.home_chan_dwell_time = 30;
        scan_start = esp_timer_get_time();
        scan_state = 1;
        esp_err_t scan_err = esp_wifi_scan_start(&params, false);
        if (scan_err != ESP_OK) {
            ESP_LOGW(TAG, "2.4 GHz scan start failed: %s", esp_err_to_name(scan_err));
            scan_state = -1;
            if (s_have_sta && !s_sta_connected) {
                if (retry_timer)
                    esp_timer_start_once(retry_timer, 3000000);
                else
                    esp_wifi_connect();
            }
        }
    }
    if (scan_state == 1) return -2;
    int result = -1;
    if (scan_state == 2) {
        wifi_ap_record_t *records = calloc(WIFI_CHOICES, sizeof(*records));
        uint16_t count = WIFI_CHOICES;
        if (records && esp_wifi_scan_get_ap_records(&count, records) == ESP_OK) {
            result = 0;
            for (int i = 0; i < count; i++) {
                const char *name = (char *)records[i].ssid;
                if (!*name) continue;
                int j = 0;
                while (j < result && strcmp(choices[j].name, name))
                    ++j;
                if (j != result) continue;
                strlcpy(choices[j].name, name, sizeof choices[j].name);
                choices[j].signal = records[i].rssi;
                choices[j].locked = records[i].authmode != WIFI_AUTH_OPEN;
                result++;
            }
        }
        free(records);
    }
    if (result < 0) esp_wifi_clear_ap_list();
    scan_state = 0;
    if (scan_only_sta && esp_wifi_set_mode(WIFI_MODE_AP) == ESP_OK) scan_only_sta = false;
    return result;
}
