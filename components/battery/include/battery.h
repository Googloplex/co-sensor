/**
 * @file battery.h
 * @brief Battery voltage monitoring for 18650 Li-Ion
 *
 * Reads battery voltage via ADC through voltage divider
 * Calculates percentage based on Li-Ion discharge curve
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "esp_adc/adc_oneshot.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Battery state
 */
typedef enum {
    BATTERY_STATE_UNKNOWN,
    BATTERY_STATE_FULL,         // > 80%
    BATTERY_STATE_NORMAL,       // 20-80%
    BATTERY_STATE_LOW,          // 10-20%
    BATTERY_STATE_CRITICAL,     // < 10%
} battery_state_t;

/**
 * @brief Battery status callback
 */
typedef void (*battery_low_cb_t)(battery_state_t state, uint8_t percent, void *user_data);

/**
 * @brief Battery configuration
 */
typedef struct {
    int adc_gpio;                   ///< ADC GPIO pin
    adc_unit_t adc_unit;            ///< ADC unit (1 or 2)
    adc_atten_t adc_atten;          ///< ADC attenuation
    float voltage_divider_ratio;    ///< Voltage divider ratio (e.g., 2.0 for 1:1 divider)
    float voltage_full;             ///< Full battery voltage (default 4.2V)
    float voltage_empty;            ///< Empty battery voltage (default 3.0V)
    uint8_t low_threshold_percent;  ///< Low battery threshold (default 20%)
    uint8_t critical_threshold_percent; ///< Critical threshold (default 10%)
    battery_low_cb_t on_low_battery;    ///< Callback for low battery
    void *user_data;                ///< User data for callback
} battery_config_t;

/**
 * @brief Battery handle
 */
typedef struct battery_handle *battery_handle_t;

/**
 * @brief Default configuration for 18650
 *
 * Assumes voltage divider: 100k + 100k (ratio 2.0)
 * Vbat -> 100k -> ADC -> 100k -> GND
 */
#define BATTERY_CONFIG_DEFAULT() { \
    .adc_gpio = 4, \
    .adc_unit = ADC_UNIT_1, \
    .adc_atten = ADC_ATTEN_DB_11, \
    .voltage_divider_ratio = 2.0f, \
    .voltage_full = 4.2f, \
    .voltage_empty = 3.0f, \
    .low_threshold_percent = 20, \
    .critical_threshold_percent = 10, \
    .on_low_battery = NULL, \
    .user_data = NULL \
}

/**
 * @brief Initialize battery monitor
 *
 * @param config Battery configuration
 * @param handle Pointer to store handle
 * @return esp_err_t ESP_OK on success
 */
esp_err_t battery_init(const battery_config_t *config, battery_handle_t *handle);

/**
 * @brief Deinitialize battery monitor
 */
esp_err_t battery_deinit(battery_handle_t handle);

/**
 * @brief Read battery voltage in millivolts
 *
 * @param handle Battery handle
 * @param voltage_mv Pointer to store voltage
 * @return esp_err_t ESP_OK on success
 */
esp_err_t battery_read_voltage_mv(battery_handle_t handle, int *voltage_mv);

/**
 * @brief Read battery voltage in volts
 *
 * @param handle Battery handle
 * @return float Voltage in volts, 0 on error
 */
float battery_read_voltage(battery_handle_t handle);

/**
 * @brief Get battery percentage (0-100)
 *
 * Uses Li-Ion discharge curve approximation
 *
 * @param handle Battery handle
 * @return uint8_t Percentage 0-100
 */
uint8_t battery_get_percent(battery_handle_t handle);

/**
 * @brief Get battery state
 *
 * @param handle Battery handle
 * @return battery_state_t Current state
 */
battery_state_t battery_get_state(battery_handle_t handle);

/**
 * @brief Check if battery is low
 *
 * @param handle Battery handle
 * @return true if below low threshold
 */
bool battery_is_low(battery_handle_t handle);

/**
 * @brief Check if battery is critical
 *
 * @param handle Battery handle
 * @return true if below critical threshold
 */
bool battery_is_critical(battery_handle_t handle);

/**
 * @brief Update battery reading and check thresholds
 *
 * Call this periodically. Will trigger callback if state changes.
 *
 * @param handle Battery handle
 * @return battery_state_t Current state
 */
battery_state_t battery_update(battery_handle_t handle);

#ifdef __cplusplus
}
#endif
