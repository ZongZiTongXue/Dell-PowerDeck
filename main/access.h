#pragma once
#include <stdbool.h>
#include "esp_http_server.h"
bool access_init(void);
bool access_enabled(void);
bool access_allowed(httpd_req_t *req);
esp_err_t access_login(httpd_req_t *req);
esp_err_t access_logout(httpd_req_t *req);
esp_err_t access_update(httpd_req_t *req);
