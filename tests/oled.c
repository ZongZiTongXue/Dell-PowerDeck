// Run the firmware renderer and SSD1306 byte path with a failing I2C transport.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "u8g2.h"

typedef void *i2c_master_bus_handle_t, *i2c_master_dev_handle_t, *QueueHandle_t;
typedef int SemaphoreHandle_t, portMUX_TYPE, esp_err_t, TickType_t;
typedef struct { int dev_addr_length, device_address, scl_speed_hz; } i2c_device_config_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_ARG 1
#define I2C_ADDR_BIT_LEN_7 7
#define ESP_RETURN_ON_ERROR(x, ...) do { if ((x) != ESP_OK) return ESP_FAIL; } while (0)
#define ESP_LOGE(...)
#define ESP_LOGI(...)
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 999
#define portMUX_INITIALIZER_UNLOCKED 0
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(n) (n)
#define vTaskDelay(n) ((void)0)
#define esp_rom_delay_us(n) ((void)0)
#define esp_timer_get_time() 0
#define xTaskGetTickCount() 1
#define taskENTER_CRITICAL(m) ((void)0)
#define taskEXIT_CRITICAL(m) ((void)0)
#define xQueueCreate(...) NULL
#define xQueueOverwrite(...) ((void)0)
#define xQueueReceive(...) 0
#define xTaskCreate(...) 0
#define i2c_master_probe(...) ESP_OK
#define i2c_master_bus_rm_device(...) ESP_OK
static unsigned devices, locks, tx, fail_at, bytes;
static bool locked;
static int take(void) { assert(!locked); locked = true; ++locks; return 1; }
#define xSemaphoreTake(a,b) take()
#define xSemaphoreGive(a) (locked = false)
static int i2c_master_bus_add_device(void *bus, i2c_device_config_t *cfg, void **dev)
{
    assert(cfg->scl_speed_hz == 100000 || cfg->scl_speed_hz == 400000);
    ++devices;
    *dev = bus;
    return ESP_OK;
}
static int i2c_master_transmit(void *dev, const uint8_t *data, size_t len, int timeout)
{
    assert(dev && len && timeout <= 35);
    if (++tx == fail_at) return ESP_FAIL;
    if (*data == 0x40) bytes += len - 1;
    return ESP_OK;
}
void u8g2_Setup_ssd1306_i2c_128x64_noname_f(u8g2_t *g, const u8g2_cb_t *rot, u8x8_msg_cb byte, u8x8_msg_cb delay)
{
    static uint8_t buf[1024];
    u8g2_SetupDisplay(g, u8x8_d_ssd1306_128x64_noname, u8x8_cad_ssd13xx_fast_i2c, byte, delay);
    u8g2_SetupBuffer(g, buf, 8, u8g2_ll_hvline_vertical_top_lsb, rot);
}
#define TAG hal_tag
#include "u8g2_esp_idf_hal.c"
#undef TAG
#include "ui.c"
deck_settings_t deck_get(void) { return (deck_settings_t){0}; }

int main(void)
{
    void *bus = (void *)1;
    fail_at = 2;
    ui_init(bus, panel_clock(false));
    assert(tx == 2 && !ui_ready() && ui_write_errors() == 1);
    ui_init(bus, panel_clock(false));
    assert(ui_ready() && devices == 1);
    uint8_t *px = u8g2_GetBufferPtr(&s_lcd), mirror[1024];
    memset(px, 0xAA, 1024);
    bytes = 0;
    assert(draw_pages(px, 1) && locks == 8 && bytes == 1024 && !locked);
    assert(draw_pages(px, 2) && locks == 8);
    px[906] ^= 1;
    assert(draw_pages(px, 3) && locks == 9 && bytes == 1032);
    assert(ui_copy_frame(mirror) && !memcmp(mirror, px, 1024));
    memset(px, 0, 1024);
    fail_at = tx + 15;
    assert(!draw_pages(px, 4) && tx == fail_at && !locked);
    assert(!ui_ready() && !ui_copy_frame(mirror) && ui_write_errors() == 2);
    ui_init(bus, panel_clock(false));
    assert(ui_ready() && devices == 1);
    bytes = 0;
    assert(draw_pages(px, 5) && bytes == 1024 && ui_copy_frame(mirror));
    assert(draw_pages(px, 10005) && bytes == 2048);
    ui_init(bus, panel_clock(true));
    assert(ui_ready() && ui_oled_khz() == 400 && devices == 2);
    fail_at = tx + 1;
    assert(!draw_pages(px, 10006) && !ui_ready());
    ui_init(bus, panel_clock(true));
    assert(ui_ready() && ui_oled_khz() == 100 && devices == 3);
    assert(panel_clock(false) == 100000 && panel_clock(true) == 400000);
    puts("PASS OLED failed init, partial write, abort, handle reuse, 8-byte patch and full resync");
}
