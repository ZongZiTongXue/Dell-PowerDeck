#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    bool started;
    bool sta_connected, temporary_ap;
    char sta_ssid[33];
    char sta_ip[16];
    char ap_ip[16];
} wifi_status_t;

/* Brings up WiFi AP and/or STA according to the saved settings and hooks
 * SNTP after the station gets an IP.  Settings changes need a reboot. */
void wifi_mgr_start(bool temporary_ap);
bool wifi_mgr_clock_ready(void);
const char *wifi_mgr_ssid(void);
const char *wifi_mgr_id(void);
void wifi_mgr_configured_name(char name[33]);
#define WIFI_CHOICES 20
typedef struct {
    char name[33];
    int8_t signal;
    bool locked;
} wifi_choice_t;
// Returns -1 on error, -2 while scanning, or the number of available choices.
int wifi_mgr_scan(bool start, wifi_choice_t *choices);
float wifi_mgr_tx_limit_dbm(void);
float wifi_mgr_rssi(void);
void wifi_mgr_get_status(wifi_status_t *out);
