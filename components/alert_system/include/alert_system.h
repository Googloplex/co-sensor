/**
 * @file alert_system.h
 * @brief Alert level management system
 *
 * Manages danger levels based on CO concentration
 * Controls LED and audio feedback based on alert level
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "geiger_audio.h"
#include "led_effects.h"

#ifdef __cplusplus
extern "C" {
#endif

// Alert levels
typedef enum {
    ALERT_SAFE = 0,             // 0-9 ppm - Green, silent
    ALERT_LOW,                  // 10-35 ppm - Yellow, slow clicks
    ALERT_MEDIUM,               // 36-100 ppm - Orange, medium clicks
    ALERT_HIGH,                 // 101-400 ppm - Red, fast clicks
    ALERT_CRITICAL,             // >400 ppm - Red strobe, continuous
    ALERT_WARMUP,               // Sensor warming up
    ALERT_LEVEL_COUNT
} alert_level_t;

// Level change callback
typedef void (*alert_level_changed_cb_t)(alert_level_t old_level, alert_level_t new_level, void *user_data);

// Alert level info
typedef struct {
    const char *name;           // Level name string
    led_color_t led_color;      // LED color
    led_effect_mode_t led_mode; // LED effect mode
    uint32_t led_period_ms;     // LED effect speed
    float geiger_rate;          // Clicks per second
} alert_level_info_t;

// Configuration
typedef struct {
    float threshold_low;            // PPM threshold for LOW level
    float threshold_medium;         // PPM threshold for MEDIUM level
    float threshold_high;           // PPM threshold for HIGH level
    float threshold_critical;       // PPM threshold for CRITICAL level
    float hysteresis_ppm;           // PPM hysteresis to prevent flickering
    alert_level_changed_cb_t on_level_changed;  // Callback for level changes
    void *user_data;                // User data passed to callback
} alert_config_t;

// Handle
typedef struct alert_handle *alert_handle_t;

/**
 * @brief Default thresholds
 */
#define ALERT_CONFIG_DEFAULT() { \
    .threshold_low = 10.0f, \
    .threshold_medium = 36.0f, \
    .threshold_high = 101.0f, \
    .threshold_critical = 400.0f, \
    .hysteresis_ppm = 5.0f, \
    .on_level_changed = NULL, \
    .user_data = NULL \
}

/**
 * @brief Initialize alert system
 *
 * @param config Alert configuration
 * @param handle Pointer to store handle
 * @return esp_err_t
 */
esp_err_t alert_init(const alert_config_t *config, alert_handle_t *handle);

/**
 * @brief Deinitialize alert system
 */
esp_err_t alert_deinit(alert_handle_t handle);

/**
 * @brief Update alert level based on CO ppm
 *
 * Checks if level changed and calls callback if configured
 *
 * @param handle Alert handle
 * @param ppm Current CO concentration
 * @return true if level changed
 */
bool alert_update(alert_handle_t handle, float ppm);

/**
 * @brief Get alert level for given PPM (without updating state)
 *
 * @param handle Alert handle
 * @param ppm CO concentration
 * @return alert_level_t
 */
alert_level_t alert_get_level(alert_handle_t handle, float ppm);

/**
 * @brief Get current alert level
 */
alert_level_t alert_get_current_level(alert_handle_t handle);

/**
 * @brief Get alert level info
 */
const alert_level_info_t *alert_get_level_info(alert_level_t level);

/**
 * @brief Get alert level name string
 */
const char *alert_get_level_name(alert_level_t level);

/**
 * @brief Check if level is dangerous (HIGH or CRITICAL)
 */
bool alert_is_dangerous(alert_level_t level);

#ifdef __cplusplus
}
#endif
