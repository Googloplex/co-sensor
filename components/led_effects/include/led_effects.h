/**
 * @file led_effects.h
 * @brief WS2812 LED effects controller
 *
 * Provides various animation effects for status indication
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Effect modes
typedef enum {
    LED_MODE_OFF,           // LED off
    LED_MODE_SOLID,         // Solid color
    LED_MODE_BREATHE,       // Slow breathing (sine wave)
    LED_MODE_PULSE,         // Faster pulsing
    LED_MODE_STROBE,        // Fast blinking
    LED_MODE_FADE_IN,       // Fade from black to color
    LED_MODE_FADE_OUT,      // Fade from color to black
} led_effect_mode_t;

// RGB color
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} led_color_t;

// Predefined colors
#define LED_COLOR_OFF       ((led_color_t){0, 0, 0})
#define LED_COLOR_RED       ((led_color_t){255, 0, 0})
#define LED_COLOR_GREEN     ((led_color_t){0, 255, 0})
#define LED_COLOR_BLUE      ((led_color_t){0, 0, 255})
#define LED_COLOR_YELLOW    ((led_color_t){255, 200, 0})
#define LED_COLOR_ORANGE    ((led_color_t){255, 100, 0})
#define LED_COLOR_PURPLE    ((led_color_t){128, 0, 255})
#define LED_COLOR_CYAN      ((led_color_t){0, 255, 255})
#define LED_COLOR_WHITE     ((led_color_t){255, 255, 255})

// Configuration
typedef struct {
    int gpio;               // WS2812 data GPIO
    int led_count;          // Number of LEDs in strip
    uint8_t max_brightness; // Max brightness (0-255)
} led_effects_config_t;

// Handle
typedef struct led_effects_handle *led_effects_handle_t;

/**
 * @brief Default configuration
 */
#define LED_EFFECTS_CONFIG_DEFAULT() { \
    .gpio = 38, \
    .led_count = 1, \
    .max_brightness = 50 \
}

/**
 * @brief Initialize LED effects controller
 */
esp_err_t led_effects_init(const led_effects_config_t *config, led_effects_handle_t *handle);

/**
 * @brief Deinitialize and free resources
 */
esp_err_t led_effects_deinit(led_effects_handle_t handle);

/**
 * @brief Set effect mode
 */
esp_err_t led_effects_set_mode(led_effects_handle_t handle, led_effect_mode_t mode);

/**
 * @brief Get current effect mode
 */
led_effect_mode_t led_effects_get_mode(led_effects_handle_t handle);

/**
 * @brief Set target color with RGB values
 */
esp_err_t led_effects_set_color(led_effects_handle_t handle, uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief Set target color with struct
 */
esp_err_t led_effects_set_color_struct(led_effects_handle_t handle, led_color_t color);

/**
 * @brief Get current target color
 */
led_color_t led_effects_get_color(led_effects_handle_t handle);

/**
 * @brief Set effect speed (period in ms)
 *
 * For breathing: full cycle time
 * For pulse: pulse period
 * For strobe: on/off period
 */
esp_err_t led_effects_set_speed(led_effects_handle_t handle, uint32_t period_ms);

/**
 * @brief Set maximum brightness (0-255)
 */
esp_err_t led_effects_set_brightness(led_effects_handle_t handle, uint8_t brightness);

/**
 * @brief Update LED (call periodically from task)
 *
 * This should be called at regular intervals (e.g., 20ms)
 * to update the LED animation
 */
esp_err_t led_effects_update(led_effects_handle_t handle);

/**
 * @brief Set LED to specific color immediately (bypasses effects)
 */
esp_err_t led_effects_set_raw(led_effects_handle_t handle, led_color_t color);

#ifdef __cplusplus
}
#endif
