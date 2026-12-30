#include "ui.h"
#include "events.h"
#include "settings.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "bus_guard.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "u8g2.h"
#include "u8g2_esp_idf_hal.h"

#include "freertos/queue.h"

#include <stdatomic.h>
static const char *TAG = "oled";
static u8g2_t s_lcd;
static atomic_bool s_ready;
static int s_init_attempts;
static i2c_master_dev_handle_t s_panel;
static atomic_uint s_write_errors, s_panel_hz;
static bool s_fast_blocked; // Renderer only. Retry fast mode after an explicit 100 → 400 change.
unsigned ui_oled_khz(void) { return s_panel_hz / 1000; }
static bool s_redraw = true;
static uint32_t s_full_ms;
static QueueHandle_t s_frames;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t s_frame[1024];
static bool s_frame_valid;
typedef struct {
    screen_t data;
    uint8_t brightness;
} render_job_t;

bool ui_ready(void)
{
    return s_ready;
}

uint32_t ui_write_errors(void) { return s_write_errors; }

static bool panel_ok(void)
{
    if (oled_io_ok()) return true;
    ++s_write_errors;
    if (s_panel_hz == OLED_FAST_HZ) s_fast_blocked = true;
    s_ready = false;
    s_redraw = true;
    taskENTER_CRITICAL(&s_mux);
    s_frame_valid = false;
    taskEXIT_CRITICAL(&s_mux);
    return false;
}

static unsigned panel_clock(bool fast)
{
    if (!fast) s_fast_blocked = false;
    return fast && !s_fast_blocked ? OLED_FAST_HZ : OLED_I2C_HZ;
}

// Only the OLED worker changes its own device handle, between frames under the bus lock.
static void ui_init(i2c_master_bus_handle_t bus, unsigned hz)
{
    if (!bus) {
        return;
    }
    s_init_attempts++;

    if (s_panel && s_panel_hz != hz) {
        s_ready = false;
        if (i2c_master_bus_rm_device(s_panel) != ESP_OK) return;
        s_panel = NULL;
        s_panel_hz = 0;
        s_redraw = true;
    }
    if (s_panel) {
        // Keep the device handle. Retrying must not allocate a new one each time.
        oled_io_begin();
        u8g2_InitDisplay(&s_lcd);
        u8g2_SetPowerSave(&s_lcd, 0);
        s_ready = panel_ok();
        if (s_ready) s_init_attempts = 0;
        return;
    }
    uint8_t addr = OLED_ADDR_0;
    bool found = (i2c_master_probe(bus, addr, 100) == ESP_OK);
    if (!found && i2c_master_probe(bus, OLED_ADDR_1, 100) == ESP_OK) {
        addr = OLED_ADDR_1;
        found = true;
    }
    if (!found) {
        /* Called again from the main loop every few seconds, so throttle the log. */
        if (s_init_attempts <= 3 || (s_init_attempts % 20) == 0) {
            ESP_LOGE(TAG,
                     "OLED not found at 0x%02X/0x%02X (attempt %d): check VCC=3V3, GND, SDA=IO%d, SCL=IO%d, "
                     "4.7k pull-ups",
                     OLED_ADDR_0, OLED_ADDR_1, s_init_attempts, (int)PIN_I2C_SDA, (int)PIN_I2C_SCL);
        }
        return;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = hz,
    };
    i2c_master_dev_handle_t dev = NULL;
    esp_err_t err = i2c_master_bus_add_device(bus, &dev_cfg, &dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OLED i2c add device failed: %s", esp_err_to_name(err));
        return;
    }

    /* Give the panel time to finish its own power-on reset before init. */
    vTaskDelay(pdMS_TO_TICKS(50));

#if OLED_USE_SH1106
    u8g2_Setup_sh1106_i2c_128x64_noname_f(&s_lcd, U8G2_R0, u8x8_byte_esp_idf_i2c,
                                          u8x8_gpio_and_delay_esp_idf);
#else
    u8g2_Setup_ssd1306_i2c_128x64_noname_f(&s_lcd, U8G2_R0, u8x8_byte_esp_idf_i2c,
                                           u8x8_gpio_and_delay_esp_idf);
#endif
    s_panel = dev;
    s_panel_hz = hz;
    s_lcd.u8x8.user_ptr = dev;
    oled_io_begin();
    u8g2_SetI2CAddress(&s_lcd, (uint16_t)(addr << 1));
    u8g2_InitDisplay(&s_lcd);
    u8g2_SetPowerSave(&s_lcd, 0);
    u8g2_ClearBuffer(&s_lcd);
    u8g2_SendBuffer(&s_lcd);
    if (!panel_ok()) return;
    s_ready = true;
    s_init_attempts = 0;
    ESP_LOGI(TAG, "OLED %s 128x64 found at 0x%02X, %d Hz, init sent", OLED_USE_SH1106 ? "SH1106" : "SSD1306",
             addr, (int)hz);
}

// Each page sets its own column/page address. Release the shared lock between
// pages so a PMBus poll never has to wait for a full 1024-byte animation frame.
static bool draw_pages(const uint8_t *px, uint32_t now)
{
    bool full = s_redraw || !s_frame_valid || now - s_full_ms >= 10000;
    if (!full && !memcmp(px, s_frame, sizeof s_frame)) return true;
    s_redraw = true; // A partial frame must be repainted even if the next job matches the old frame.
    for (unsigned y = 0; y < 8; ++y) {
        unsigned first = 0, end = 16;
        if (!full) {
            unsigned base = y * 128;
            while (first < end && !memcmp(px + base + first * 8, s_frame + base + first * 8, 8)) ++first;
            if (first == end) continue;
            while (end > first && !memcmp(px + base + (end - 1) * 8, s_frame + base + (end - 1) * 8, 8)) --end;
        }
        if (!bus_enter()) return false;
        oled_io_begin();
        u8g2_UpdateDisplayArea(&s_lcd, first, y, end - first, 1);
        bus_leave();
        if (!panel_ok()) return false;
    }
    if (full) s_full_ms = now;
    s_redraw = false;
    taskENTER_CRITICAL(&s_mux);
    memcpy(s_frame, px, sizeof s_frame);
    s_frame_valid = true;
    taskEXIT_CRITICAL(&s_mux);
    return true;
}

static void renderer(void *arg)
{
    render_job_t job;
    int contrast = -1;
    bool sleeping = false;
    uint32_t last_try = 0;
    uint32_t next_frame = 0;
    uint8_t mode = 0, index = 0;
    TickType_t wait = portMAX_DELAY;
    for (;;) {
        // A new job can interrupt the animation immediately for an alarm or wakeup.
        if (!xQueueReceive(s_frames, &job, wait) && !mode) continue;
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        uint8_t active = cat_saver(job.data.saver) && !job.data.popup && !job.data.maintenance &&
                         !job.data.boot && !job.data.event.kind && !job.data.wifi_notice ? job.data.saver : 0;
        if (mode != active) {
            mode = active;
            index = 0;
            next_frame = now;
        }
        wait = portMAX_DELAY;
        if (mode) {
            int32_t left = (int32_t)(next_frame - now);
            if (left > 0) {
                wait = pdMS_TO_TICKS(left) + 1;
                continue;
            }
            job.data.animation_frame = index;
        }
        if (settings_try_lock()) {
            events_flush(now);
            settings_unlock();
        }
        unsigned hz = panel_clock(job.data.cfg.oled_fast);
        if (arg && (s_ready ? s_panel_hz != hz : now - last_try >= (s_init_attempts >= 3 ? 3000u : 750u))) {
            last_try = now;
            if (bus_enter()) {
                ui_init(arg, hz);
                bus_leave();
                contrast = -1;
                sleeping = false;
            }
        }
        if (!s_ready) continue;
        bool blank = job.data.saver == SAVER_BLANK && !job.data.popup && !job.data.maintenance;
        if (blank != sleeping) {
            if (!bus_enter()) continue;
            oled_io_begin();
            u8g2_SetPowerSave(&s_lcd, blank ? 1 : 0);
            bus_leave();
            if (!panel_ok()) continue;
            sleeping = blank;
            s_redraw = true;
        }
        if (contrast != job.brightness) {
            if (!bus_enter()) continue;
            oled_io_begin();
            u8g2_SetContrast(&s_lcd, (uint8_t)(job.brightness * 255 / 100));
            bus_leave();
            if (!panel_ok()) continue;
            contrast = job.brightness;
        }
        screen_draw(&s_lcd, &job.data);
        const uint8_t *px = u8g2_GetBufferPtr(&s_lcd);
        if (!draw_pages(px, now)) continue;
        if (mode) {
            // Same order as OLED_Update() followed by Delay_ms(30) in the source.
            index = (index + 1) % CAT_FRAMES;
            next_frame = (uint32_t)(esp_timer_get_time() / 1000) + CAT_DELAY_MS;
            wait = pdMS_TO_TICKS(CAT_DELAY_MS);
        }
    }
}

void ui_start(i2c_master_bus_handle_t bus)
{
    ui_init(bus, panel_clock(deck_get().oled_fast));
    s_frames = xQueueCreate(1, sizeof(render_job_t));
    if (!s_frames || xTaskCreate(renderer, "oled", 5120, bus, 2, NULL) != pdPASS)
        ESP_LOGE(TAG, "Could not start OLED worker");
}

void ui_submit(const screen_t *s, uint8_t brightness)
{
    render_job_t job = {*s, brightness};
    if (s_frames) xQueueOverwrite(s_frames, &job);
}

bool ui_copy_frame(uint8_t *buffer)
{
    taskENTER_CRITICAL(&s_mux);
    bool ready = s_frame_valid;
    if (ready) memcpy(buffer, s_frame, sizeof(s_frame));
    taskEXIT_CRITICAL(&s_mux);
    return ready;
}

static int requested_page = -1, preview_level = -1;
static int64_t preview_until;
static atomic_int actual_page;
void ui_current(uint8_t page)
{
    actual_page = page;
}
int ui_page(void)
{
    return actual_page;
}
void ui_preview(int brightness, int page)
{
    int64_t deadline = esp_timer_get_time() + 3000000;
    taskENTER_CRITICAL(&s_mux);
    if (page >= 0) requested_page = page;
    if (brightness >= 0) {
        preview_level = brightness;
        preview_until = deadline;
    }
    taskEXIT_CRITICAL(&s_mux);
}
int ui_view(uint8_t *brightness)
{
    int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&s_mux);
    int page = requested_page;
    requested_page = -1;
    if (preview_level >= 0 && now < preview_until) *brightness = preview_level;
    taskEXIT_CRITICAL(&s_mux);
    return page;
}
