// Exercise the production Wi-Fi event loop with deterministic ESP-IDF events and no hardware.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "settings.h"
#include "events.h"
typedef int esp_err_t, esp_timer_handle_t, esp_netif_t, wifi_mode_t, esp_event_base_t;
typedef int i2c_master_bus_handle_t, nvs_handle_t, wifi_init_config_t, wifi_event_ap_staconnected_t,
            wifi_event_ap_stadisconnected_t;
typedef struct fake_timeval_t { long tv_sec; } fake_timeval_t;
#define timeval fake_timeval_t
typedef struct { void (*callback)(void *); const char *name; } esp_timer_create_args_t;
typedef struct { void (*sync_cb)(fake_timeval_t *); } esp_sntp_config_t;
typedef struct { int ip; } esp_netif_ip_info_t;
typedef struct { esp_netif_ip_info_t ip_info; } ip_event_got_ip_t;
typedef struct { struct { int type; struct { struct { int addr; } ip4; } u_addr; } ip; } esp_netif_dns_info_t;
typedef struct { int status; } wifi_event_sta_scan_done_t;
typedef struct { int reason, ssid_len; char ssid[33]; } wifi_event_sta_disconnected_t;
typedef struct { char ssid[33]; int rssi, authmode; } wifi_ap_record_t;
typedef struct { int show_hidden, scan_type; struct { int passive; } scan_time; } wifi_scan_config_t;
typedef struct { struct { char ssid[32], password[64]; struct { int authmode; } threshold;
    struct { int capable, required; } pmf_cfg; int scan_method, sort_method, ssid_len, channel, max_connection, authmode;
} sta, ap; } wifi_config_t;
enum { ESP_OK, ESP_ERR_INVALID_STATE, WIFI_EVENT, IP_EVENT, WIFI_EVENT_SCAN_DONE, WIFI_EVENT_STA_START,
    WIFI_EVENT_STA_STOP, WIFI_EVENT_STA_CONNECTED, WIFI_EVENT_STA_DISCONNECTED, WIFI_EVENT_AP_START,
    WIFI_EVENT_AP_STOP, WIFI_EVENT_AP_STACONNECTED, WIFI_EVENT_AP_STADISCONNECTED, IP_EVENT_STA_LOST_IP,
    IP_EVENT_STA_GOT_IP, WIFI_MODE_NULL, WIFI_MODE_STA, WIFI_MODE_AP, WIFI_MODE_APSTA,
    WIFI_AUTH_OPEN, WIFI_AUTH_WPA2_PSK, WIFI_CONNECT_AP_BY_SIGNAL, WIFI_ALL_CHANNEL_SCAN,
    WIFI_SCAN_TYPE_ACTIVE, WIFI_SCAN_TYPE_PASSIVE, ESP_IPADDR_TYPE_V4 };
#define ESP_LOGE(...)
#define ESP_LOGI(...)
#define ESP_LOGW(...)
#define ESP_EVENT_DEFINE_BASE(x) static const int x = 1000 + __LINE__
#define ESP_ERROR_CHECK(x) ((void)0)
#define ESP_ERROR_CHECK_WITHOUT_ABORT(x) ((void)0)
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(x) ((void)0)
#define taskEXIT_CRITICAL(x) ((void)0)
#define strlcpy(d,s,n) snprintf(d,n,"%s",s)
#define WIFI_INIT_CONFIG_DEFAULT() 0
#define WIFI_SCAN_PARAMS_DEFAULT_CONFIG() (wifi_scan_config_t){0}
#define ESP_NETIF_SNTP_DEFAULT_CONFIG(host) {0}
#define esp_netif_sntp_init(...) 0
#define esp_netif_sntp_start() 0
#define esp_sntp_setservername(...)
#define esp_netif_init() 0
#define esp_event_loop_create_default() 0
#define esp_netif_create_default_wifi_sta() NULL
#define esp_netif_create_default_wifi_ap() NULL
#define esp_netif_dhcps_stop(...)
#define esp_netif_get_ip_info(...) -1
#define esp_ip4addr_ntoa(p,out,n) snprintf(out,n,"10.0.0.2")
#define esp_timer_get_time() fake_now
#define esp_timer_is_active(x) false
#define esp_timer_start_once(...)
#define esp_timer_stop(...)
#define esp_event_post(base,id,...) (posted=(id),0)
#define esp_wifi_get_mode(p) (*(p)=radio_mode,0)
#define esp_wifi_set_mode(m) (radio_mode=(m),0)
#define esp_wifi_get_max_tx_power(...) -1
#define esp_wifi_sta_get_rssi(...) -1
#define esp_wifi_scan_start(...) 0
#define esp_wifi_scan_get_ap_num(...) -1
#define esp_wifi_scan_get_ap_record(...) -1
#define esp_wifi_clear_ap_list()
#define esp_wifi_scan_stop()
#define esp_wifi_set_config(i,sc) (applied=*(sc),0)
#define esp_wifi_connect() (attempts++,0)
#define esp_wifi_disconnect() (disconnects++,0)
#define inet_addr(x) 0
#define nvs_open(...) -1
#define nvs_get_str(...) -1
#define nvs_set_str(...) -1
#define nvs_commit(...) -1
#define nvs_close(...)
static int posted, attempts, disconnects, radio_mode = WIFI_MODE_AP, journal_count;
static int64_t fake_now = 100;
static app_settings_t settings;
static wifi_config_t applied;
static event_t last_failure;
bool settings_lock(void) { return true; }
bool settings_try_lock(void) { return true; }
void settings_unlock(void) {}
app_settings_t *settings_get(void) { return &settings; }
const saved_wifi_t *router_at(const app_settings_t *s, unsigned i) { return i ? &s->additional[i-1] : &s->router; }
void events_add(event_t e) { last_failure=e; journal_count++; }
void portal_start(void) {}
deck_settings_t deck_get(void) { return (deck_settings_t){0}; }
void panel_ssid(char out[33],const char *base,unsigned tail,const char *id,const char mac[13]) {}
void pmbus_snapshot(pmbus_data_t *out) { *out=(pmbus_data_t){0}; }
bool panel_id(char out[33],const char *model,const char mac[13]) { return false; }
#include "wifi_mgr.c"
static void tick(void) {
    assert(deadline > fake_now);
    fake_now = deadline;
    radio_event(RADIO_TIMEOUT);
}
static void select_network(const char *name) {
    assert(!wifi_mgr_connect(name) && posted == MANUAL_CONNECT);
    assert(wifi_mgr_connect(name)); // Reject overlapping switches.
    int before = disconnects;
    radio_event(posted);
    assert(disconnects == before);
    tick(); tick();
    if (phase == SWITCH_STA) wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_START, NULL);
    assert(!switching && connecting && !strcmp(applied.sta.ssid, name));
}
static void got_ip(void) {
    ip_event_got_ip_t got = {0};
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, NULL);
    assert(!s_sta_connected);
    wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &got);
    assert(s_sta_connected && *s_sta_ip && !connecting);
}
static void reject(int reason) {
    wifi_event_sta_disconnected_t ev = {.reason=reason};
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &ev);
}
int main(void) {
    s_started = s_have_ap = s_ap_active = true;
    settings.ap_enabled = settings.wifi_enabled = true;
    settings.router = (saved_wifi_t){"Home", "first-pass"};
    assert(wifi_mgr_connect("missing"));
    select_network("Home");
    assert(radio_mode == WIFI_MODE_APSTA && attempts == 1);
    got_ip();
    assert(close_ap_pending);
    tick();
    assert(radio_mode == WIFI_MODE_STA);
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_AP_STOP, NULL);
    settings.additional[0] = (saved_wifi_t){"Other", "old-password"};
    select_network("Other");
    assert(disconnects == 1 && !s_sta_connected);
    reject(202);
    assert(connecting && !strcmp(trying, "Home"));
    got_ip();
    wifi_issue_t rows[SAVED_WIFI_MAX]; char pending_name[33];
    assert(wifi_mgr_issues(rows, SAVED_WIFI_MAX, pending_name)==1 && !*pending_name);
    assert(rows[0].reason==202 && !strcmp(rows[0].ssid,"Other"));
    assert(journal_count==1 && last_failure.kind==EV_WIFI_FAILED && last_failure.metric==2);
    select_network("Other"); reject(202); got_ip();
    assert(journal_count==1);
    strcpy(settings.additional[0].pass,"new-password");
    select_network("Other");
    assert(!strcmp(applied.sta.password,"new-password"));
    got_ip();
    assert(!wifi_mgr_issues(rows, SAVED_WIFI_MAX, pending_name));
    select_network("Other");
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, NULL);
    tick();
    assert(last_failure.id==NET_DHCP && !s_sta_connected);
    tick(); // even if the driver didn't send a disconnect
    assert(connecting && !strcmp(trying,"Home"));
    reject(201);
    assert(last_failure.id==201 && radio_mode==WIFI_MODE_APSTA && !connecting);
    settings.additional[0] = (saved_wifi_t){0};
    strcpy(settings.router.pass, "corrected");
    tick();
    assert(scanning && !saved[1].ssid[0] && !strcmp(saved[0].pass,"corrected"));
    puts("PASS AP-only live join, DHCP, fallback, credential retry, error retention, deduplication, reconnect");
}
