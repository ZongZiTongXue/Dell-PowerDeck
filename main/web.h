#pragma once

#include "esp_err.h"

/* Starts the HTTP server (call after WiFi is up, but it also works on AP-only). */
esp_err_t web_start(void);
