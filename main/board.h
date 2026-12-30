#pragma once

/* Dell PowerDeck server PSU controller -- ESP32-C3 (ESP-IDF 6.1)
 *
 * Pin map frozen in HARDWARE-NOTES.md (final revision):
 *
 *   IO0  AC_OK        input  (PSU open-drain / pulled up, 1k series + 100nF)
 *   IO1  PS_ON        output -> Q2 DTC143ZCA base (HIGH = transistor ON = PS_ON_L pulled low)
 *   IO2  (unused)     strapping, 10k pull-up to 3V3
 *   IO3  I2C SDA      shared bus: OLED + PSU PMBus, 4.7k pull-up to 3V3
 *   IO4  I2C SCL      shared bus: OLED + PSU PMBus, 4.7k pull-up to 3V3
 *   IO5  PS_INT_L     input  (active low, 1k + 4.7k pull-up + 100nF)
 *   IO6  STATUS_LED   output, active high
 *   IO7  PWR_OK       input  (PSU open-drain / pulled up, 1k series + 100nF)
 *   IO8  (unused)     strapping, MUST be high at boot, 10k pull-up to 3V3
 *   IO9  BOOT button  input, active low (strapping pin; held low at reset = download mode)
 *   IO10 PS_KILL      output -> Q1 DTC143ZCA base (HIGH = transistor ON = PS_KILL_L pulled low)
 *   IO18 USB D-       native USB Serial/JTAG
 *   IO19 USB D+       native USB Serial/JTAG
 *   IO20 UART0 RX     log mirror
 *   IO21 UART0 TX     log mirror
 */

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "hal/i2c_types.h"

/* control outputs: GPIO HIGH -> DTC143ZCA conducts -> PSU pin pulled low */
#define PIN_PS_ON GPIO_NUM_1
#define PIN_PS_KILL GPIO_NUM_10

/* sense inputs (active levels as seen at the ESP32 pin) */
#define PIN_AC_OK GPIO_NUM_0
#define PIN_PWR_OK GPIO_NUM_7
#define PIN_PS_INT_L GPIO_NUM_5

/* user interface */
#define PIN_STATUS_LED GPIO_NUM_6
#define PIN_BOOT_BUTTON GPIO_NUM_9

/* shared I2C bus */
#define PIN_I2C_SDA GPIO_NUM_3
#define PIN_I2C_SCL GPIO_NUM_4
#define BOARD_I2C_PORT I2C_NUM_0

#define PMBUS_I2C_HZ (100 * 1000) /* PMBus / SMBus standard mode  */
#define OLED_I2C_HZ PMBUS_I2C_HZ  /* Default for the shared bus. */
#define OLED_FAST_HZ 400000

#define OLED_ADDR_0 0x3C
#define OLED_ADDR_1 0x3D

/* OLED controller: 0 = SSD1306 (default), 1 = SH1106 (some "compatible" modules).
 * If the log shows the panel ACKs at 0x3C and tx bytes are sent but the screen
 * stays dark, try changing this to 1 and rebuild. */
#define OLED_USE_SH1106 0

/* electrical defaults */
#define BOARD_LED_ACTIVE_LEVEL 1 /* GPIO high = LED on            */
#define BOARD_BTN_ACTIVE_LEVEL 0 /* button shorts pin to GND      */

/* timing */
#define PSU_START_STEP_MS 10       /* PS_KILL -> PS_ON gap          */
#define PSU_STOP_STEP_MS 10        /* PS_ON release -> PS_KILL gap  */
#define PSU_PWR_OK_TIMEOUT_MS 3000 /* max wait for PWR_OK after start */
#define PSU_TELEMETRY_ON_MS 500    /* PMBus poll while ON           */
#define PSU_TELEMETRY_OFF_MS 1000  /* PMBus poll while OFF/FAULT    */
