#include "system_info.h"
#include <math.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "driver/temperature_sensor.h"
#include "esp_chip_info.h"
#include "esp_app_desc.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_log.h"

static temperature_sensor_handle_t sensor;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static float chip_temp = NAN;
static uint32_t sequence, valid_samples;
static float minimum = NAN, maximum = NAN;
static double total;
static char chip_name[28];

void system_info_init(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    snprintf(chip_name, sizeof chip_name, "ESP32-C3 r%u.%u", chip.revision / 100, chip.revision % 100);
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    esp_err_t err = temperature_sensor_install(&cfg, &sensor);
    if (err == ESP_OK) {
        err = temperature_sensor_enable(sensor);
        if (err != ESP_OK) temperature_sensor_uninstall(sensor);
    }
    if (err != ESP_OK) {
        sensor = NULL;
        ESP_LOGW("deck", "Chip temperature unavailable: %s", esp_err_to_name(err));
    }
}

// Only the controller touches the sensor. HTTP and OLED share the latest sample.
void system_info_tick(uint32_t now)
{
    static uint32_t last;
    static bool sampled;
    if (!sensor || (sampled && now - last < 2000)) return;
    last = now;
    sampled = true;
    float c;
    bool ok = temperature_sensor_get_celsius(sensor, &c) == ESP_OK && c >= -10 && c <= 80;
    taskENTER_CRITICAL(&lock);
    chip_temp = ok ? c : NAN;
    if (ok) {
        ++valid_samples;
        total += c;
        minimum = fminf(minimum, c);
        maximum = fmaxf(maximum, c);
    }
    ++sequence;
    taskEXIT_CRITICAL(&lock);
}

system_info_t system_info_get(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();
    taskENTER_CRITICAL(&lock);
    float c = chip_temp;
    uint32_t seq = sequence, n = valid_samples;
    float low = minimum, high = maximum;
    double sum = total;
    taskEXIT_CRITICAL(&lock);
    return (system_info_t){.uptime = (uint32_t)(esp_timer_get_time() / 1000000),
                           .free_heap = esp_get_free_heap_size(),
                           .chip_temp = c,
                           .chip_min = low,
                           .chip_max = high,
                           .chip_mean = n ? sum / n : NAN,
                           .temp_count = n,
                           .temp_seq = seq,
                           .chip = chip_name,
                           .version = desc->version,
                           .date = desc->date,
                           .time = desc->time,
                           .idf = desc->idf_ver};
}
