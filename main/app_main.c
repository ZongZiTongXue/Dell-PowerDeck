#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_pm.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "nvs_flash.h"

#include "esp_app_desc.h"
#include "board.h"
#include "bus_guard.h"
SemaphoreHandle_t deck_i2c;
#include "button.h"
#include "pmbus.h"
#include "psu_ctrl.h"
#include "sched.h"
#include "settings.h"
#include "ui.h"
#include "web.h"
#include "wifi_mgr.h"

#define FW_VERSION (esp_app_get_description()->version)

static const char *TAG = "deck";

static button_t s_button;

static i2c_master_bus_handle_t s_bus;

static inline uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static esp_err_t i2c_bus_open(int sda, int scl, i2c_master_bus_handle_t *out)
{
    i2c_master_bus_config_t cfg = {
        .i2c_port = BOARD_I2C_PORT,
        .sda_io_num = (gpio_num_t)sda,
        .scl_io_num = (gpio_num_t)scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    return i2c_new_master_bus(&cfg, out);
}

/* 9 SCL clocks + STOP: frees a slave still holding SDA low after an MCU reset. */
static void i2c_bus_recover(int sda, int scl)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << sda) | (1ULL << scl),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    if (gpio_config(&io) != ESP_OK) {
        return;
    }
    gpio_set_level((gpio_num_t)sda, 1);
    gpio_set_level((gpio_num_t)scl, 1);
    esp_rom_delay_us(10);
    for (int i = 0; i < 9 && gpio_get_level((gpio_num_t)sda) == 0; i++) {
        gpio_set_level((gpio_num_t)scl, 0);
        esp_rom_delay_us(5);
        gpio_set_level((gpio_num_t)scl, 1);
        esp_rom_delay_us(5);
    }
    /* STOP: SDA rises while SCL is high */
    gpio_set_level((gpio_num_t)scl, 0);
    esp_rom_delay_us(5);
    gpio_set_level((gpio_num_t)sda, 0);
    esp_rom_delay_us(5);
    gpio_set_level((gpio_num_t)scl, 1);
    esp_rom_delay_us(5);
    gpio_set_level((gpio_num_t)sda, 1);
    esp_rom_delay_us(10);
}

static void i2c_bus_bringup(void)
{
    // Never drive PS_INT_L as a fallback I2C pin.
    i2c_bus_recover(PIN_I2C_SDA, PIN_I2C_SCL);
    esp_err_t err = i2c_bus_open(PIN_I2C_SDA, PIN_I2C_SCL, &s_bus);
    if (err != ESP_OK) ESP_LOGE(TAG, "I2C unavailable: %s", esp_err_to_name(err));
}

const char *system_reset_reason(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
        return "POWERON";
    case ESP_RST_EXT:
        return "EXT pin";
    case ESP_RST_SW:
        return "SW (esp_restart)";
    case ESP_RST_PANIC:
        return "PANIC";
    case ESP_RST_INT_WDT:
        return "INT_WDT";
    case ESP_RST_TASK_WDT:
        return "TASK_WDT";
    case ESP_RST_WDT:
        return "WDT";
    case ESP_RST_DEEPSLEEP:
        return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:
        return "BROWNOUT";
    case ESP_RST_USB:
        return "USB";
    case ESP_RST_JTAG:
        return "JTAG";
    case ESP_RST_PWR_GLITCH:
        return "PWR_GLITCH";
    case ESP_RST_CPU_LOCKUP:
        return "CPU_LOCKUP";
    default:
        return "UNKNOWN";
    }
}

static void led_update(uint32_t now)
{
    bool on;
    switch (psu_ctrl_state()) {
    case PSU_STATE_ON:
        on = true;
        break;
    case PSU_STATE_STARTING:
        on = ((now / 100) & 1u) != 0; /* 5 Hz blink */
        break;
    case PSU_STATE_FAULT:
        on = ((now / 250) & 1u) != 0; /* 2 Hz blink */
        break;
    case PSU_STATE_OFF:
    default:
        on = (now % 2000u) < 80u; /* short heartbeat every 2 s */
        break;
    }
    gpio_set_level(PIN_STATUS_LED, (on == (BOARD_LED_ACTIVE_LEVEL != 0)) ? 1 : 0);
}

static void run_controller(deck_settings_t cfg);

static bool run_startup(deck_settings_t cfg, bool *temporary_ap)
{
    startup_t boot = {.start = now_ms(), .fast = cfg.fast_boot && !cfg.self_test};
    const app_settings_t *net = settings_get();
    bool can_hide_ap = !net->ap_enabled || (net->wifi_enabled && *net->router.ssid && !net->keep_ap);
    screen_t s = {.cfg = cfg, .ap_disabled = can_hide_ap};
    uint32_t frame = 0;
    while (true) {
        psu_ctrl_tick();
        uint32_t now = now_ms();
        system_info_tick(now);
        bool pressed = gpio_get_level(PIN_BOOT_BUTTON) == BOARD_BTN_ACTIVE_LEVEL;
        pmbus_snapshot(&s.pm);
        psu_supervise(&s.pm, pressed);
        bool test = cfg.self_test && (boot.active || (now - boot.start >= 300 && psu_auto_ready(&s.pm)));
        // A press that starts on the fault screen belongs to that screen, even if AC just returned.
        if (pressed && s.popup) return false;
        boot_phase_t phase = startup_step(&boot, now, pressed, test);
        psu_fault_t fault = psu_ctrl_fault();
        // Show missing AC promptly without latching a fault while the PSU is still powering up.
        if (!fault && !psu_ctrl_ac_ok() && psu_ctrl_state() == PSU_STATE_OFF &&
            (now - boot.start >= 100 || phase == BOOT_DONE)) fault = PSU_FAULT_AC_LOST;
        if (fault) {
            s.state = PSU_STATE_FAULT;
            s.alarm = 0x10000u | fault;
            events_alarm(s.alarm, &s.pm, psu_ctrl_alert(), now, &s.alerts);
            s.now_ms = now;
            s.elapsed = now - boot.start;
            if (!s.popup || phase == BOOT_DONE || now - frame >= 60) {
                s.popup = true;
                ui_submit(&s, fault == PSU_FAULT_AC_LOST ? 8 : 100);
                frame = now;
            }
        }
        s.ap_requested = *temporary_ap = s.ap_disabled && boot.ap_requested;
        if (phase == BOOT_DONE) {
            if (cfg.self_test && !boot.cancelled && !boot.holding && psu_ctrl_ac_ok()) psu_inhibit_start();
            return !boot.cancelled && (!cfg.self_test || boot.holding) && psu_ctrl_state() == PSU_STATE_OFF;
        }
        if (fault || (boot.fast && phase == BOOT_LOADING && !boot.cancelled && !s.popup)) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (phase == BOOT_SAVED && !settings_factory_reset()) phase = BOOT_FAILED;
        if (phase != s.boot || s.popup || now - frame >= 60) {
            frame = now;
            s.boot = phase;
            s.elapsed = now - boot.start;
            s.progress = boot.progress;
            s.state = psu_ctrl_state();
            s.alarm = 0;
            s.popup = false;
            ui_submit(&s, 100);
        }
        if (phase == BOOT_SAVED) {
            vTaskDelay(pdMS_TO_TICKS(750));
            esp_restart();
        }
        if (phase == BOOT_FAILED) {
            vTaskDelay(pdMS_TO_TICKS(2000));
            return false;
        }
        led_update(now);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "==================================================");
    ESP_LOGI(TAG, " Dell PowerDeck  fw %s", FW_VERSION);
    ESP_LOGI(TAG, " ESP-IDF %s   target %s", IDF_VER, CONFIG_IDF_TARGET);
    ESP_LOGI(TAG, " reset reason: %s", system_reset_reason());
    ESP_LOGI(TAG, "==================================================");

    setenv("TZ", "CST-8", 1);
    tzset();

    deck_i2c = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(deck_i2c ? ESP_OK : ESP_ERR_NO_MEM);
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        psu_ctrl_init();
        ESP_LOGE(TAG, "NVS unavailable: %s. Outputs off, settings preserved for recovery",
                 esp_err_to_name(err));
        i2c_bus_bringup();
        ui_start(s_bus);
        screen_t failure = {
            .state = PSU_STATE_FAULT, .popup = true, .alarm = 0x40000, .cfg.scroll_speed = 24};
        ui_submit(&failure, 100);
        return;
    }

    settings_init();
    events_init();
    sched_init();

    psu_ctrl_init(); /* safe default: PS_ON=0, PS_KILL=0 (PSU off) */
    gpio_config_t btn = {
        .pin_bit_mask = 1ULL << PIN_BOOT_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&btn));

    i2c_bus_bringup();
    pmbus_prepare(s_bus);
    ui_start(s_bus);
    deck_settings_t cfg = deck_get();
    system_info_init();
    bool temporary_ap = false;
    bool cold = esp_reset_reason() == ESP_RST_POWERON;
    bool start = psu_boot_plan(cold, cfg.boot_mode);
    if (!cold) cfg.self_test = false; // A software restart, OTA or watchdog must not energize the load.
    if (pmbus_start() != ESP_OK) ESP_LOGE(TAG, "PMBus task unavailable");
    bool allow_start = run_startup(cfg, &temporary_ap);
    if (start && allow_start && !psu_ac_qualified()) {
        // On a cold start the panel can receive standby power before AC_OK rises.
        // Give the PSU a bounded settling window without latching a standby interruption.
        uint32_t began = now_ms();
        while (now_ms() - began < 3000 && psu_ctrl_state() == PSU_STATE_OFF) {
            psu_ctrl_tick();
            if (gpio_get_level(PIN_BOOT_BUTTON) == BOARD_BTN_ACTIVE_LEVEL) {
                allow_start = false;
                break;
            }
            pmbus_data_t pm;
            pmbus_snapshot(&pm);
            psu_supervise(&pm, false);
            if (psu_auto_ready(&pm)) break;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    psu_finish_startup();
    if (start && allow_start) {
        // Keep servicing the GPIO state machine before Wi-Fi initialization can delay it.
        pmbus_data_t pm;
        uint32_t began = now_ms();
        bool requested = false, cancelled = false;
        do {
            psu_ctrl_tick();
            pmbus_snapshot(&pm);
            bool pressed = gpio_get_level(PIN_BOOT_BUTTON) == BOARD_BTN_ACTIVE_LEVEL;
            psu_supervise(&pm, pressed);
            if (pressed) {
                cancelled = true;
                psu_ctrl_request_off();
                break;
            }
            if (psu_ctrl_state() == PSU_STATE_FAULT || psu_ctrl_state() == PSU_STATE_ON) break;
            if (!requested && psu_auto_ready(&pm)) {
                if (!psu_ctrl_request_on()) break;
                requested = true;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        } while (requested || now_ms() - began < 3000);
        if (!cancelled && !requested) psu_inhibit_start();
        if (psu_ctrl_state() == PSU_STATE_ON) events_add((event_t){.kind = EV_RESTORED});
    }
    s_button.blocked = true; // Require a stable release before accepting any operating gesture.
    s_button.changed = now_ms();
    wifi_mgr_start(temporary_ap);
    wifi_status_t network;
    wifi_mgr_get_status(&network);
    if (network.started) web_start();
    run_controller(cfg);
}

static void select_page(screen_t *s, int page, uint32_t now, uint32_t *since)
{
    s->page = (uint8_t)(page % PAGE_COUNT);
    *since = now;
}

static void key_action(screen_t *s, int action, uint32_t now, uint32_t *since)
{
    int page = s->page;
    switch (action) {
    case KEY_NEXT:
        page = screen_step(s, 1);
        break;
    case KEY_PREV:
        page = screen_step(s, -1);
        break;
    case KEY_STYLE:
        if (settings_lock()) {
            deck_settings_t cfg = deck_get();
            cfg.style = (cfg.style + 1) % STYLE_COUNT;
            if (deck_save(&cfg)) s->cfg = cfg;
            settings_unlock();
        }
        break;
    case KEY_HOME:
        page = PAGE_HOME;
        break;
    case KEY_INPUT:
        page = PAGE_INPUT;
        break;
    case KEY_OUTPUT:
        page = PAGE_OUTPUT;
        break;
    case KEY_SYSTEM:
        page = PAGE_SYSTEM;
        break;
    case KEY_ABOUT:
        page = PAGE_ABOUT;
        break;
    case KEY_SESSION:
        page = PAGE_SESSION;
        break;
    case KEY_VOLTAGE:
        page = PAGE_VOLTAGE;
        break;
    case KEY_STATUS:
        page = PAGE_STATUS;
        break;
    case KEY_NET:
        page = PAGE_NET;
        break;
    default:
        return;
    }
    select_page(s, page, now, since);
}

// Change policy only on transitions. No automatic sleep: keep the control loop and USB active.
static void update_cpu_policy(bool standby)
{
    static int previous = -1;
    if (previous == (int)standby) return;
    previous = standby;
    esp_pm_config_t config = {.min_freq_mhz = standby ? 40 : 160,
                              .max_freq_mhz = standby ? 80 : 160,
                              .light_sleep_enable = false};
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_pm_configure(&config));
}

static void run_controller(deck_settings_t cfg)
{
    screen_t s = {.cfg = cfg, .page = cfg.start_page};
    uint32_t activity = now_ms(), since = activity, last_frame = 0, missing = 0;
    bool suspect = false, ac_returned = false;
    uint8_t prev_brightness = settings_get()->brightness;
    psu_state_t press_state = PSU_STATE_OFF;
    uint32_t press_alarm = 0;
    uint16_t press_ms = cfg.hold_ms;
    bool press_cancelled = false, wifi_pending = false;
    uint32_t notice_start = 0, event_start = 0;
    for (;;) {
        psu_ctrl_tick();
        if (psu_ctrl_take_int_event()) pmbus_refresh();
        uint32_t now = now_ms();
        pmbus_snapshot(&s.pm);
        bool abort_recovery = psu_recovery_seconds() >= 0 && gpio_get_level(PIN_BOOT_BUTTON) == BOARD_BTN_ACTIVE_LEVEL;
        bool ac_back = psu_ctrl_ac_ok();
        if (ac_back && !ac_returned) pmbus_refresh();
        ac_returned = ac_back;
        psu_supervise(&s.pm, abort_recovery);
        s.recovery_wait = psu_recovery_wait();
        if (abort_recovery) s_button = (button_t){.blocked = true, .raw = true, .changed = now};
        int recovery = psu_recovery_seconds();
        s.recovery = recovery < 0 ? 0 : recovery == 0 ? 255 : (uint8_t)recovery;
        if (psu_ctrl_state() == PSU_STATE_ON && output_missing(&s.pm)) {
            if (!suspect) {
                suspect = true;
                missing = now;
            }
            // Require a new confirming measurement, never extrapolate from a stalled poll.
            if (now - missing >= 3000 && (int32_t)(s.pm.sampled_ms - missing) >= 3000)
                psu_ctrl_report_output_lost();
        } else
            suspect = false;
        cfg = deck_get();
        psu_output_limit(cfg.max_minutes);
        maintenance_t maintenance = psu_maintenance();
        bool maintenance_changed = maintenance != s.maintenance;
        // A remote saver edit does not count as physical activity. Re-evaluate the
        // current idle interval immediately, even if the display was powered down.
        bool idle_changed = cfg.saver_s != s.cfg.saver_s || cfg.saver_on_s != s.cfg.saver_on_s ||
                            cfg.saver_mode != s.cfg.saver_mode;
        if (s.state != psu_ctrl_state() || maintenance_changed) activity = now;
        s.state = psu_ctrl_state();
        s.maintenance = maintenance;
        if (cfg.start_page != s.cfg.start_page || cfg.style != s.cfg.style) {
            select_page(&s, cfg.start_page != s.cfg.start_page ? cfg.start_page : s.page, now, &since);
            activity = now;
        }
        s.cfg = cfg;
        s.order = page_order_get();
        uint8_t level = settings_get()->brightness;
        int jump = ui_view(&level);
        if (jump >= 0 && !s.maintenance && !s.popup) {
            select_page(&s, jump, now, &since);
            activity = now;
        }
        bool alert = psu_ctrl_alert();
        uint32_t alarm = alarm_code(&s.pm, psu_ctrl_fault(), alert);
        bool added = events_alarm(alarm, &s.pm, alert, now, &s.alerts);
        if (event_sticky(&s.event) && (s.state == PSU_STATE_ON || s.state == PSU_STATE_STARTING))
            s.event.kind = EV_NONE;
        if (s.event.kind && !event_sticky(&s.event) && now - event_start >= 4000) s.event.kind = EV_NONE;
        bool standby = cfg.standby_eco && s.state == PSU_STATE_OFF && !alarm && !s.maintenance;
        update_cpu_policy(standby);
        bool alarm_changed = s.alarm != alarm || added;
        if (alarm_changed) {
            // A pending tap from the normal page must not acknowledge a new fault.
            s_button.clicks = 0;
            if (s_button.down || s_button.raw) {
                s_button.blocked = true;
            }
            s.alarm = alarm;
            s.popup = alarm != 0;
            since = activity = now;
        }
        bool pressed = gpio_get_level(PIN_BOOT_BUTTON) == BOARD_BTN_ACTIVE_LEVEL;
        bool wake = s.saver && pressed;
        if (wake) {
            activity = since = now;
            s.saver = 0;
            s_button = (button_t){.blocked = true, .raw = true, .changed = now};
        }
        bool was_down = s_button.down;
        button_event_t ev = button_update(&s_button, pressed, now, cfg.hold_ms);
        // Give the page a full rotation interval after a cancelled hold.
        if (was_down && !s_button.down && !s_button.clicks && ev == BTN_NONE) since = now;
        if (!was_down && s_button.down) {
            press_state = s.state;
            press_ms = cfg.hold_ms;
            press_alarm = alarm;
            press_cancelled = s.maintenance;
        }
        if (s_button.down &&
            (s.state != press_state || alarm != press_alarm || s.maintenance || press_ms != cfg.hold_ms))
            press_cancelled = true;
        s.hold = press_cancelled || (event_sticky(&s.event) && !s.popup) ? 0 : button_progress(&s_button, now, cfg.hold_ms);
        if (s_button.down) activity = now;
        if (ev && !s.maintenance && !alarm_changed) {
            activity = now;
            s.wifi_notice = false;
            if (!s.popup && event_sticky(&s.event)) {
                // Acknowledge only. Neither a held key nor a tap can re-energize the load.
                if (ev == BTN_CLICK) {
                    s.event.kind = EV_NONE;
                    since = now;
                }
            } else if (ev == BTN_HOLD && !press_cancelled) {
                if (s.state == PSU_STATE_ON || s.state == PSU_STATE_STARTING)
                    psu_ctrl_request_off();
                else if (s.state == PSU_STATE_FAULT || (s.popup && alarm)) {
                    psu_ctrl_clear_fault();
                    if (s.pm.online) pmbus_clear_faults();
                    // A present AC interruption will immediately re-latch. Keep its prompt visible.
                    s.popup = alarm == (0x10000 | PSU_FAULT_AC_LOST) && !psu_ctrl_ac_ok();
                } else
                    psu_ctrl_request_on();
            } else if (ev != BTN_HOLD && s.popup) {
                s.popup = false;
                if (ev == BTN_DOUBLE || s.state == PSU_STATE_FAULT) select_page(&s, PAGE_STATUS, now, &since);
            } else if (ev != BTN_HOLD) {
                key_action(&s,
                           ev == BTN_CLICK    ? cfg.click
                           : ev == BTN_DOUBLE ? cfg.double_click
                                              : cfg.triple_click,
                           now, &since);
            }
        }
        if (cfg.cycle_s && !s.event.kind && !s.wifi_notice && !s.saver && !s.popup && !s_button.down && !s_button.clicks &&
            now - since >= cfg.cycle_s * 1000u)
            select_page(&s, screen_step(&s, 1), now, &since);
        system_info_tick(now); // Refresh the shared 2 s sample before evaluating temperature rules.
        sched_tick(now, &s.pm, s.state == PSU_STATE_ON);
        event_t next;
        if (events_take(&next) && !event_sticky(&s.event)) {
            s.event = next;
            event_start = since = activity = now;
            s.saver = 0;
            if (event_sticky(&next)) {
                s_button.clicks = 0;
                if (s_button.down || s_button.raw) s_button.blocked = true;
            }
        }
        // Slow down rendering only after inactivity. Button feedback and alerts stay responsive.
        uint32_t frame_ms = (cat_saver(s.saver) || s.saver == SAVER_FACE) ? 100 : standby && now - activity > 5000 && !s_button.down && !ev && jump < 0
                                ? (s.saver ? 500 : 200) : 100;
        if (idle_changed || alarm_changed || maintenance_changed || wake || now - last_frame >= frame_ms) {
            last_frame = now;
            s.now_ms = now;
            s.sys = system_info_get();
            strlcpy(s.uuid, wifi_mgr_id(), sizeof s.uuid);
            s.output_seconds = psu_output_seconds();
            s.shutdown = sched_next_shutdown();
            s.elapsed = now - since;
            s.ac_ok = psu_ctrl_ac_ok();
            s.pwr_ok = psu_ctrl_pwr_ok();
            {
                // Detect a new STA address even on the home page or in the screensaver.
                wifi_status_t wifi;
                wifi_mgr_get_status(&wifi);
                if (strcmp(s.sta_ip, wifi.sta_ip)) {
                    wifi_pending = wifi.sta_connected && wifi.sta_ip[0];
                    s.wifi_notice = false;
                }
                if (s.wifi_notice && (now - notice_start >= 4000 || jump >= 0)) s.wifi_notice = false;
                if (wifi_pending && !s.popup && !s.maintenance && !s.event.kind && !s_button.down) {
                    s.wifi_notice = true;
                    wifi_pending = false;
                    activity = since = notice_start = now;
                }
                s.network_started = wifi.started;
                s.sta_enabled = wifi.sta_ssid[0] != 0;
                bool use_sta = wifi.sta_ip[0] || !wifi.ap_ip[0];
                strlcpy(s.ssid, use_sta ? wifi.sta_ssid : wifi_mgr_ssid(), sizeof s.ssid);
                strlcpy(s.sta_ip, wifi.sta_ip, sizeof s.sta_ip);
                strlcpy(s.ap_ip, wifi.ap_ip, sizeof s.ap_ip);
            }
            ui_current(s.page);
            if (level != prev_brightness) {
                activity = now;
                prev_brightness = level;
            }
            s.idle_ms = now - activity;
            uint8_t mode = screen_idle_mode(&s, s_button.down || s_button.clicks || pressed);
            if (!s.saver && mode) s.saver_seed = now ^ (uint32_t)esp_timer_get_time();
            s.saver = mode;
            if (s.saver) {
                s.idle_ms -= screen_idle_delay(&s);
                level = s.saver == SAVER_BLANK ? 0 : 1;
            }
            if (s.popup && s.alarm == (0x10000u | PSU_FAULT_AC_LOST) && !s.ac_ok) level = 8;
            else if (s.popup && level < 35) level = 35;
            if (!s.saver && !s.popup && !s.maintenance && !s.event.kind && !s.wifi_notice &&
                cfg.dim_s && now - activity >= cfg.dim_s * 1000u && level > 1)
                level = 1;
            ui_submit(&s, level);
        }
        led_update(now);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
