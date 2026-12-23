#pragma once
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
extern SemaphoreHandle_t deck_i2c;
static inline bool bus_enter(void)
{
    return xSemaphoreTake(deck_i2c, pdMS_TO_TICKS(400)) == pdTRUE;
}
static inline void bus_leave(void)
{
    xSemaphoreGive(deck_i2c);
}
