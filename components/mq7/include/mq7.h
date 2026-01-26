/**
 * @file mq7.h
 * @brief MQ-7 Carbon Monoxide sensor driver
 *
 * MQ-7 is a semiconductor gas sensor that detects CO (10-1000ppm)
 * Uses ADC to read analog voltage from sensor
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "esp_adc/adc_oneshot.h"

#ifdef __cplusplus
extern "C" {
#endif

// Sensor state
typedef enum {
    MQ7_STATE_IDLE,
    MQ7_STATE_WARMING_UP,
    MQ7_STATE_READY,
    MQ7_STATE_ERROR
} mq7_state_t;

// Configuration
typedef struct {
    int adc_gpio;                   // ADC GPIO pin
    adc_unit_t adc_unit;            // ADC unit (1 or 2)
    adc_atten_t adc_atten;          // ADC attenuation
    uint32_t warmup_time_sec;       // Warmup time in seconds
    float r_load_kohm;              // Load resistor value in kOhm
    bool simulate;                  // Use simulated values
} mq7_config_t;

// Sensor handle
typedef struct mq7_handle *mq7_handle_t;

/**
 * @brief Default configuration
 */
#define MQ7_CONFIG_DEFAULT() { \
    .adc_gpio = 12, \
    .adc_unit = ADC_UNIT_1, \
    .adc_atten = ADC_ATTEN_DB_12, \
    .warmup_time_sec = 60, \
    .r_load_kohm = 10.0f, \
    .simulate = false \
}

/**
 * @brief Initialize MQ-7 sensor
 *
 * @param config Sensor configuration
 * @param handle Pointer to store handle
 * @return esp_err_t ESP_OK on success
 */
esp_err_t mq7_init(const mq7_config_t *config, mq7_handle_t *handle);

/**
 * @brief Deinitialize sensor and free resources
 */
esp_err_t mq7_deinit(mq7_handle_t handle);

/**
 * @brief Get current sensor state
 */
mq7_state_t mq7_get_state(mq7_handle_t handle);

/**
 * @brief Check if sensor is still warming up
 */
bool mq7_is_warming_up(mq7_handle_t handle);

/**
 * @brief Get warmup progress (0-100%)
 */
uint8_t mq7_get_warmup_progress(mq7_handle_t handle);

/**
 * @brief Get remaining warmup time in seconds
 */
uint32_t mq7_get_warmup_remaining(mq7_handle_t handle);

/**
 * @brief Read raw ADC value
 */
esp_err_t mq7_read_raw(mq7_handle_t handle, int *raw);

/**
 * @brief Read voltage in millivolts
 */
esp_err_t mq7_read_voltage_mv(mq7_handle_t handle, int *voltage_mv);

/**
 * @brief Read CO concentration in PPM
 *
 * Uses calibrated R0 value and sensor curve
 * Returns 0 if sensor is not ready
 */
float mq7_read_ppm(mq7_handle_t handle);

/**
 * @brief Calibrate sensor in clean air
 *
 * Should be called after warmup in clean air environment
 * Stores R0 value in NVS
 */
esp_err_t mq7_calibrate(mq7_handle_t handle);

/**
 * @brief Load calibration from NVS
 */
esp_err_t mq7_load_calibration(mq7_handle_t handle);

/**
 * @brief Get calibrated R0 value
 */
float mq7_get_r0(mq7_handle_t handle);

/**
 * @brief Get current Rs/R0 ratio
 */
float mq7_get_ratio(mq7_handle_t handle);

#ifdef __cplusplus
}
#endif
