/**
 * @file app_config.h
 * @brief CO-Sensor application configuration
 */

#pragma once

#include "sdkconfig.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// GPIO Configuration
// =============================================================================

// I2C for OLED Display (SSD1309)
#define APP_I2C_SDA_GPIO        ((gpio_num_t)CONFIG_CO_SENSOR_I2C_SDA)
#define APP_I2C_SCL_GPIO        ((gpio_num_t)CONFIG_CO_SENSOR_I2C_SCL)
#define APP_I2C_PORT            I2C_NUM_0
#define APP_I2C_FREQ_HZ         400000

// MQ-7 CO Sensor (ADC)
#define APP_MQ7_GPIO            ((gpio_num_t)CONFIG_CO_SENSOR_MQ7_GPIO)
#define APP_MQ7_ADC_UNIT        ADC_UNIT_1
#define APP_MQ7_ADC_ATTEN       ADC_ATTEN_DB_12

// Piezo Buzzer (PWM)
#define APP_BUZZER_GPIO         ((gpio_num_t)CONFIG_CO_SENSOR_BUZZER_GPIO)
#define APP_BUZZER_LEDC_TIMER   LEDC_TIMER_0
#define APP_BUZZER_LEDC_CHANNEL LEDC_CHANNEL_0
#define APP_BUZZER_LEDC_MODE    LEDC_LOW_SPEED_MODE

// WS2812 RGB LED (RMT)
#define APP_LED_GPIO            ((gpio_num_t)CONFIG_CO_SENSOR_LED_GPIO)
#define APP_LED_COUNT           1

// =============================================================================
// Timing Configuration
// =============================================================================

// Sensor warmup
#define APP_WARMUP_TIME_SEC     CONFIG_CO_SENSOR_WARMUP_TIME

// Task periods (milliseconds)
#define APP_SENSOR_PERIOD_MS    100
#define APP_DISPLAY_PERIOD_MS   33      // ~30 FPS
#define APP_LED_PERIOD_MS       20      // 50 Hz

// =============================================================================
// Alert Thresholds (PPM)
// =============================================================================

#define ALERT_THRESHOLD_LOW         10
#define ALERT_THRESHOLD_MEDIUM      36
#define ALERT_THRESHOLD_HIGH        101
#define ALERT_THRESHOLD_CRITICAL    400

// =============================================================================
// Display Configuration
// =============================================================================

#define DISPLAY_WIDTH           128
#define DISPLAY_HEIGHT          64
#define DISPLAY_I2C_ADDR        0x3C

// =============================================================================
// Geiger Audio Configuration
// =============================================================================

#define GEIGER_CLICK_FREQ_HZ    4000
#define GEIGER_CLICK_DURATION_US 3000

// Click rates (clicks per second) for each level
#define GEIGER_RATE_SAFE        0.0f
#define GEIGER_RATE_LOW         0.5f
#define GEIGER_RATE_MEDIUM      3.0f
#define GEIGER_RATE_HIGH        15.0f
#define GEIGER_RATE_CRITICAL    50.0f

// =============================================================================
// Debug / Simulation
// =============================================================================

#ifdef CONFIG_CO_SENSOR_SIMULATE
#define APP_SIMULATE_SENSOR     1
#else
#define APP_SIMULATE_SENSOR     0
#endif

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
