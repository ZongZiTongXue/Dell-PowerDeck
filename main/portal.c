#include "portal.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static void portal_task(void *arg)
{
    struct sockaddr_in local = {
        .sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = inet_addr(AP_ADDRESS)};
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0 || bind(fd, (struct sockaddr *)&local, sizeof local) < 0) {
        ESP_LOGW("portal", "DNS unavailable; use " AP_PORTAL);
        if (fd >= 0) close(fd);
        vTaskDelete(NULL);
        return;
    }
    uint8_t buf[544];
    for (;;) {
        struct sockaddr_in peer;
        socklen_t len = sizeof peer;
        int n = recvfrom(fd, buf, 512, 0, (struct sockaddr *)&peer, &len);
        if (n < 0) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (((peer.sin_addr.s_addr ^ local.sin_addr.s_addr) & htonl(0xffffff00u)) != 0) continue;
        size_t bytes = portal_reply(buf, n, sizeof buf);
        if (bytes) sendto(fd, buf, bytes, 0, (struct sockaddr *)&peer, len);
    }
}
void portal_start(void)
{
    if (xTaskCreate(portal_task, "portal", 3072, NULL, 2, NULL) != pdPASS)
        ESP_LOGW("portal", "DNS task unavailable");
}
