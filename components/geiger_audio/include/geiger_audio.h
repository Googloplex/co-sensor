/**
 * @file geiger_audio.h
 * @brief Geiger counter sound effect generator
 *
 * Generates random clicking sounds similar to a Geiger counter
 * Click rate proportional to radiation/danger level
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Configuration
typedef struct {
    int gpio;               // Buzzer GPIO pin
    uint32_t click_freq_hz; // Click tone frequency
    uint32_t click_duration_us; // Click duration in microseconds
} geiger_config_t;

// Handle
typedef struct geiger_handle *geiger_handle_t;

/**
 * @brief Default configuration
 */
#define GEIGER_CONFIG_DEFAULT() { \
    .gpio = 19, \
    .click_freq_hz = 4000, \
    .click_duration_us = 3000 \
}

/**
 * @brief Initialize Geiger audio generator
 */
esp_err_t geiger_init(const geiger_config_t *config, geiger_handle_t *handle);

/**
 * @brief Deinitialize and free resources
 */
esp_err_t geiger_deinit(geiger_handle_t handle);

/**
 * @brief Enable/disable audio output
 */
esp_err_t geiger_enable(geiger_handle_t handle, bool enable);

/**
 * @brief Check if audio is enabled
 */
bool geiger_is_enabled(geiger_handle_t handle);

/**
 * @brief Set click rate
 *
 * @param handle Geiger handle
 * @param clicks_per_sec Average clicks per second (0 = silent, 50+ = continuous)
 */
esp_err_t geiger_set_rate(geiger_handle_t handle, float clicks_per_sec);

/**
 * @brief Get current click rate
 */
float geiger_get_rate(geiger_handle_t handle);

/**
 * @brief Manually trigger a single click
 *
 * Useful for UI feedback sounds
 */
esp_err_t geiger_click(geiger_handle_t handle);

/**
 * @brief Set click tone frequency
 */
esp_err_t geiger_set_frequency(geiger_handle_t handle, uint32_t freq_hz);

/**
 * @brief Set click duration
 */
esp_err_t geiger_set_duration(geiger_handle_t handle, uint32_t duration_us);

/**
 * @brief Play test tone for specified duration
 *
 * @param handle Geiger handle
 * @param duration_ms Duration in milliseconds
 */
esp_err_t geiger_test_tone(geiger_handle_t handle, uint32_t duration_ms);

#ifdef __cplusplus
}
#endif
