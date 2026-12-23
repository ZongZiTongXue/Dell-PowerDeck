#include "access.h"
#include <stdio.h>
#include <string.h>
#include "esp_random.h"
#include "esp_timer.h"
#include "mbedtls/constant_time.h"
#include "mbedtls/platform_util.h"
#include "psa/crypto.h"
#include "nvs.h"
#include "cJSON.h"

// One HTTP task owns this state. Cookies are never persisted across boots.
typedef struct {
    uint32_t version;
    uint8_t salt[16], verifier[32];
} credential_t;
static credential_t admin;
typedef struct {
    char id[49];
    int64_t until;
} login_t;
static login_t logins[4];
static unsigned next_slot, failures;
static int64_t retry_at;
static char cookie_header[128];

bool access_init(void)
{
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    nvs_handle_t h;
    if (nvs_open("d495e", NVS_READWRITE, &h) != ESP_OK) return false;
    size_t bytes = sizeof(admin);
    esp_err_t res = nvs_get_blob(h, "admin", &admin, &bytes);
    nvs_close(h);
    return res == ESP_ERR_NVS_NOT_FOUND || (res == ESP_OK && bytes == sizeof admin && admin.version == 1);
}
bool access_enabled(void)
{
    return admin.version == 1;
}
static bool derive(const char *password, const credential_t *cfg, uint8_t key[32])
{
    psa_key_derivation_operation_t op = PSA_KEY_DERIVATION_OPERATION_INIT;
    bool ok = psa_key_derivation_setup(&op, PSA_ALG_PBKDF2_HMAC(PSA_ALG_SHA_256)) == PSA_SUCCESS &&
              psa_key_derivation_input_integer(&op, PSA_KEY_DERIVATION_INPUT_COST, 12000) == PSA_SUCCESS &&
              psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SALT, cfg->salt,
                                             sizeof(cfg->salt)) == PSA_SUCCESS &&
              psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_PASSWORD,
                                             (const uint8_t *)password, strlen(password)) == PSA_SUCCESS &&
              psa_key_derivation_output_bytes(&op, key, 32) == PSA_SUCCESS;
    psa_key_derivation_abort(&op);
    return ok;
}
static login_t *session(httpd_req_t *req)
{
    char cookies[512];
    if (httpd_req_get_hdr_value_str(req, "Cookie", cookies, sizeof cookies) != ESP_OK) return NULL;
    char *state = NULL;
    for (char *p = strtok_r(cookies, "; ", &state); p; p = strtok_r(NULL, "; ", &state)) {
        if (strncmp(p, "deck=", 5) || strlen(p + 5) != 48) continue;
        for (unsigned i = 0; i < 4; i++)
            if (logins[i].until > esp_timer_get_time() && !mbedtls_ct_memcmp(logins[i].id, p + 5, 48))
                return &logins[i];
    }
    return NULL;
}
bool access_allowed(httpd_req_t *req)
{
    return !access_enabled() || session(req) != NULL;
}
static esp_err_t reply(httpd_req_t *req, const char *error)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (!error) return httpd_resp_sendstr(req, "{\"ok\":true}");
    httpd_resp_set_status(req, "400 Bad Request");
    char json[160];
    snprintf(json, sizeof json, "{\"ok\":false,\"error\":\"%s\"}", error);
    return httpd_resp_sendstr(req, json);
}
static void issue(httpd_req_t *req)
{
    login_t *s = &logins[next_slot++ % 4];
    uint8_t bytes[24];
    esp_fill_random(bytes, sizeof bytes);
    for (unsigned i = 0; i < sizeof bytes; i++)
        snprintf(s->id + 2 * i, 3, "%02x", bytes[i]);
    s->until = esp_timer_get_time() + 8LL * 3600 * 1000000;
    snprintf(cookie_header, sizeof cookie_header, "deck=%s; Path=/; Max-Age=28800; HttpOnly; SameSite=Strict",
             s->id);
    httpd_resp_set_hdr(req, "Set-Cookie", cookie_header);
}
esp_err_t access_logout(httpd_req_t *req)
{
    login_t *s = session(req);
    if (s) memset(s, 0, sizeof *s);
    httpd_resp_set_hdr(req, "Set-Cookie", "deck=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
    return reply(req, NULL);
}
static const char *authorize(httpd_req_t *req, cJSON *j, bool change)
{
    if (!cJSON_IsObject(j)) return "请求格式错误";
    if (esp_timer_get_time() < retry_at) return "请稍后再试";
    const char *old = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "password"));
    if (access_enabled()) {
        uint8_t scratch[32];
        bool ok = old && strlen(old) <= 64 && derive(old, &admin, scratch) &&
                  !mbedtls_ct_memcmp(scratch, admin.verifier, 32);
        mbedtls_platform_zeroize(scratch, sizeof scratch);
        if (!ok) {
            if (failures < 6) ++failures;
            retry_at = esp_timer_get_time() + (1LL << failures) * 500000;
            return "密码错误，请稍后重试";
        }
        failures = 0;
    }
    if (change) {
        const char *pass = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "next"));
        bool remove = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "remove"));
        credential_t next = {0};
        if (!remove) {
            if (!pass || strlen(pass) < 8 || strlen(pass) > 64) return "后台密码须为 8–64 字节";
            next.version = 1;
            esp_fill_random(next.salt, sizeof next.salt);
            if (!derive(pass, &next, next.verifier)) return "密码设置失败";
        }
        nvs_handle_t h;
        if (nvs_open("d495e", NVS_READWRITE, &h) != ESP_OK) return "无法访问配置";
        esp_err_t e = remove ? nvs_erase_key(h, "admin") : nvs_set_blob(h, "admin", &next, sizeof next);
        bool ok = e == ESP_OK && nvs_commit(h) == ESP_OK;
        nvs_close(h);
        if (!ok) return "无法保存密码";
        admin = next;
        memset(logins, 0, sizeof logins);
    }
    if (access_enabled()) issue(req);
    return NULL;
}
static esp_err_t credentials(httpd_req_t *req, bool change)
{
    char buf[900];
    size_t n = 0;
    if (!req->content_len || req->content_len >= sizeof buf) return reply(req, "内容过长");
    while (n < req->content_len) {
        int r = httpd_req_recv(req, buf + n, req->content_len - n);
        if (r <= 0) {
            mbedtls_platform_zeroize(buf, sizeof buf);
            return ESP_FAIL;
        }
        n += r;
    }
    buf[n] = 0;
    cJSON *j = cJSON_Parse(buf);
    mbedtls_platform_zeroize(buf, sizeof buf);
    const char *error = authorize(req, j, change);
    cJSON *v;
    cJSON_ArrayForEach(v, j) if (cJSON_IsString(v))
        mbedtls_platform_zeroize(v->valuestring, strlen(v->valuestring));
    cJSON_Delete(j);
    return reply(req, error);
}
esp_err_t access_login(httpd_req_t *req)
{
    return credentials(req, false);
}
esp_err_t access_update(httpd_req_t *req)
{
    return credentials(req, true);
}
