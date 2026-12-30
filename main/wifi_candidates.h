#pragma once
#include "settings.h"
#include <string.h>

typedef struct { bool station, hotspot, fallback; } wifi_plan_t;

static inline wifi_plan_t wifi_boot_plan(const app_settings_t *cfg, bool temporary)
{
    bool sta = !temporary && cfg->wifi_enabled && cfg->router.ssid[0];
    bool fallback = sta && cfg->ap_enabled && !cfg->keep_ap;
    return (wifi_plan_t){sta, temporary || (cfg->ap_enabled && !fallback), fallback};
}

// One score per saved SSID, independent of how many APs fit in the web list.
typedef struct {
    int8_t best[SAVED_WIFI_MAX];
    unsigned tried;
} wifi_candidates_t;

static inline void candidate_seen(wifi_candidates_t *set, const saved_wifi_t *saved,
                                  const char *ssid, int8_t rssi, bool locked)
{
    for (unsigned i = 0; i < SAVED_WIFI_MAX && *saved[i].ssid; ++i) {
        if (strcmp(ssid, saved[i].ssid) || locked != !!*saved[i].pass) continue;
        if (!set->best[i] || rssi > set->best[i]) set->best[i] = rssi < 0 ? rssi : -1;
    }
}

static inline int candidate_next(wifi_candidates_t *set, const saved_wifi_t *saved)
{
    int pick = -1;
    for (unsigned i = 0; i < SAVED_WIFI_MAX && *saved[i].ssid; ++i) {
        if (set->tried & (1u << i)) continue;
        // Unseen (including hidden) networks come after all visible matches.
        if (pick < 0 || (set->best[i] && (!set->best[pick] || set->best[i] > set->best[pick]))) pick = i;
    }
    if (pick >= 0) set->tried |= 1u << pick;
    return pick;
}
