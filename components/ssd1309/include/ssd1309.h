/**
 * @file ssd1309.h
 * @brief SSD1309 OLED display driver for ESP-IDF
 *
 * 128x64 monochrome OLED via I2C
 * Compatible with SSD1306 command set
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

// Display dimensions
#define SSD1309_WIDTH   128
#define SSD1309_HEIGHT  64
#define SSD1309_PAGES   (SSD1309_HEIGHT / 8)

// Default I2C address
#define SSD1309_I2C_ADDR    0x3C

// Drawing colors
typedef enum {
    SSD1309_COLOR_BLACK = 0,
    SSD1309_COLOR_WHITE = 1,
    SSD1309_COLOR_INVERT = 2
} ssd1309_color_t;

// Configuration structure
typedef struct {
    i2c_port_t i2c_port;        ///< I2C port number
    uint8_t i2c_addr;           ///< I2C address (default 0x3C)
    int sda_gpio;               ///< SDA GPIO number
    int scl_gpio;               ///< SCL GPIO number
    uint32_t i2c_freq_hz;       ///< I2C frequency in Hz
    uint8_t width;              ///< Display width
    uint8_t height;             ///< Display height
} ssd1309_config_t;

// Display handle (opaque pointer)
typedef struct ssd1309* ssd1309_handle_t;

/**
 * @brief Initialize SSD1309 display
 *
 * @param config Display configuration
 * @param handle Pointer to store handle
 * @return esp_err_t ESP_OK on success
 */
esp_err_t ssd1309_init(const ssd1309_config_t *config, ssd1309_handle_t *handle);

/**
 * @brief Deinitialize display and free resources
 */
esp_err_t ssd1309_deinit(ssd1309_handle_t handle);

/**
 * @brief Clear framebuffer (fill with black)
 */
void ssd1309_clear(ssd1309_handle_t handle);

/**
 * @brief Fill framebuffer with color
 */
void ssd1309_fill(ssd1309_handle_t handle, ssd1309_color_t color);

/**
 * @brief Update display from framebuffer
 */
esp_err_t ssd1309_update(ssd1309_handle_t handle);

/**
 * @brief Set display brightness (0-255)
 */
esp_err_t ssd1309_set_brightness(ssd1309_handle_t handle, uint8_t brightness);

/**
 * @brief Invert display colors
 */
esp_err_t ssd1309_invert(ssd1309_handle_t handle, bool invert);

/**
 * @brief Turn display on/off
 */
esp_err_t ssd1309_power(ssd1309_handle_t handle, bool on);

// =============================================================================
// Drawing primitives
// =============================================================================

/**
 * @brief Draw a single pixel
 */
void ssd1309_draw_pixel(ssd1309_handle_t handle, int16_t x, int16_t y, ssd1309_color_t color);

/**
 * @brief Get pixel value at position
 */
bool ssd1309_get_pixel(ssd1309_handle_t handle, int16_t x, int16_t y);

/**
 * @brief Draw horizontal line
 */
void ssd1309_draw_hline(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t w, ssd1309_color_t color);

/**
 * @brief Draw vertical line
 */
void ssd1309_draw_vline(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t h, ssd1309_color_t color);

/**
 * @brief Draw line between two points
 */
void ssd1309_draw_line(ssd1309_handle_t handle, int16_t x0, int16_t y0, int16_t x1, int16_t y1, ssd1309_color_t color);

/**
 * @brief Draw rectangle outline
 */
void ssd1309_draw_rect(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t w, int16_t h, ssd1309_color_t color);

/**
 * @brief Draw filled rectangle
 */
void ssd1309_fill_rect(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t w, int16_t h, ssd1309_color_t color);

/**
 * @brief Draw circle outline
 */
void ssd1309_draw_circle(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t r, ssd1309_color_t color);

/**
 * @brief Draw filled circle
 */
void ssd1309_fill_circle(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t r, ssd1309_color_t color);

/**
 * @brief Draw bitmap from PROGMEM
 */
void ssd1309_draw_bitmap(ssd1309_handle_t handle, int16_t x, int16_t y,
                         const uint8_t *bitmap, int16_t w, int16_t h,
                         ssd1309_color_t color);

#ifdef __cplusplus
}
#endif
