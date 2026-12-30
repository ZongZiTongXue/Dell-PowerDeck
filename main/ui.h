#pragma once
#include "driver/i2c_master.h"
#include "screen.h"

void ui_start(i2c_master_bus_handle_t bus);
void ui_submit(const screen_t *s, uint8_t brightness);
bool ui_copy_frame(uint8_t *buffer);
bool ui_ready(void);
uint32_t ui_write_errors(void);
unsigned ui_oled_khz(void);

void ui_preview(int brightness, int page);
int ui_view(uint8_t *brightness);
void ui_current(uint8_t page);
int ui_page(void);
