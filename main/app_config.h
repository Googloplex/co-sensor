/**
 * @file app_config.h
 * @brief CO-Sensor application configuration
 *
 * All hardware settings in one place. No menuconfig bullshit.
 */

#pragma once

#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// GPIO Configuration
// =============================================================================

// I2C for OLED Display (SSD1309)
#define APP_I2C_SDA_GPIO        GPIO_NUM_8
#define APP_I2C_SCL_GPIO        GPIO_NUM_9
#define APP_I2C_PORT            I2C_NUM_0
#define APP_I2C_FREQ_HZ         400000

// MQ-7 CO Sensor (ADC)
#define APP_MQ7_GPIO            GPIO_NUM_12
#define APP_MQ7_ADC_UNIT        ADC_UNIT_2
#define APP_MQ7_ADC_ATTEN       ADC_ATTEN_DB_11

// Piezo Buzzer (PWM)
#define APP_BUZZER_GPIO         GPIO_NUM_14

// WS2812 RGB LED (RMT)
#define APP_LED_GPIO            GPIO_NUM_48
#define APP_LED_COUNT           1

// Battery Monitor (ADC)
#define APP_BATTERY_GPIO        GPIO_NUM_4
#define APP_BATTERY_ADC_UNIT    ADC_UNIT_1
#define APP_BATTERY_ADC_ATTEN   ADC_ATTEN_DB_11

// =============================================================================
// Timing Configuration
// =============================================================================

// Sensor warmup (seconds)
#define APP_WARMUP_TIME_SEC     60

// Task periods (milliseconds)
#define APP_SENSOR_PERIOD_MS    100
#define APP_DISPLAY_PERIOD_MS   33      // ~30 FPS
#define APP_LED_PERIOD_MS       20      // 50 Hz

// =============================================================================
// Alert Thresholds (PPM)
// =============================================================================

// Set to 1 for high sensitivity, 0 for standard thresholds
#define ALERT_HIGH_SENSITIVITY      1

#if ALERT_HIGH_SENSITIVITY
    #define ALERT_THRESHOLD_LOW         5
    #define ALERT_THRESHOLD_MEDIUM      15
    #define ALERT_THRESHOLD_HIGH        50
    #define ALERT_THRESHOLD_CRITICAL    150
#else
    #define ALERT_THRESHOLD_LOW         10
    #define ALERT_THRESHOLD_MEDIUM      36
    #define ALERT_THRESHOLD_HIGH        101
    #define ALERT_THRESHOLD_CRITICAL    400
#endif

// =============================================================================
// Display Configuration
// =============================================================================

#define DISPLAY_WIDTH           128
#define DISPLAY_HEIGHT          64
#define DISPLAY_I2C_ADDR        0x3C

// =============================================================================
// Geiger Audio Configuration
// =============================================================================

#define GEIGER_CLICK_FREQ_HZ    1000    // 1kHz - resonance frequency
#define GEIGER_CLICK_DURATION_US 5000   // 5ms click

// Click rates (clicks per second) for each alert level
#define GEIGER_RATE_SAFE        0.2f    // Slow background clicks
#define GEIGER_RATE_LOW         2.0f
#define GEIGER_RATE_MEDIUM      8.0f
#define GEIGER_RATE_HIGH        25.0f
#define GEIGER_RATE_CRITICAL    60.0f

// Dynamic geiger: rate scales with ppm (not just alert level)
#define GEIGER_DYNAMIC_RATE     1 // 0= disable, 1=enable

// Alert hysteresis (prevents level bouncing)
#define ALERT_HYSTERESIS_PPM    2.0f  // 5/

// =============================================================================
// Battery Configuration
// =============================================================================

// Voltage divider: Vbat -> 100k -> ADC -> 100k -> GND
#define BATTERY_VOLTAGE_DIVIDER     2.0f
#define BATTERY_VOLTAGE_FULL        4.2f
#define BATTERY_VOLTAGE_EMPTY       3.0f
#define BATTERY_LOW_PERCENT         20
#define BATTERY_CRITICAL_PERCENT    10
#define APP_BATTERY_PERIOD_MS       5000

// =============================================================================
// Debug / Simulation
// =============================================================================

// Set to 1 to use fake sensor values (for testing without hardware)
#define APP_SIMULATE_SENSOR     0

// Log tags
#define TAG_MAIN        "CO_MAIN"
#define TAG_SENSOR      "CO_SENSOR"
#define TAG_DISPLAY     "CO_DISPLAY"
#define TAG_AUDIO       "CO_AUDIO"
#define TAG_LED         "CO_LED"
#define TAG_ALERT       "CO_ALERT"

#ifdef __cplusplus
}
#endif
