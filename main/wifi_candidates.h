#pragma once
#include "settings.h"
#include <string.h>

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
