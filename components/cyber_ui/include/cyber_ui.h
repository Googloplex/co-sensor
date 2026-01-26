/**
 * @file cyber_ui.h
 * @brief Cyberpunk-style UI for transparent OLED display
 *
 * Provides futuristic interface elements optimized for
 * transparent SSD1309 display with glitch effects and
 * cyberpunk aesthetics.
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "ssd1309.h"
#include "alert_system.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief UI screen types
 */
typedef enum {
    CYBER_SCREEN_BOOT,      ///< Boot/splash screen
    CYBER_SCREEN_WARMUP,    ///< Sensor warmup screen
    CYBER_SCREEN_MAIN,      ///< Main monitoring screen
    CYBER_SCREEN_ALERT,     ///< Alert screen with warnings
    CYBER_SCREEN_MENU,      ///< Settings menu (future)
    CYBER_SCREEN_MAX
} cyber_screen_t;

/**
 * @brief Animation state for UI effects
 */
typedef struct {
    uint32_t frame_count;       ///< Current frame number
    uint32_t glitch_timer;      ///< Glitch effect timer
    uint8_t scanline_pos;       ///< Scanline position
    bool glitch_active;         ///< Glitch effect active
    uint8_t glitch_intensity;   ///< Glitch intensity 0-255
} cyber_anim_state_t;

/**
 * @brief UI configuration
 */
typedef struct {
    ssd1309_handle_t display;   ///< Display handle
    bool enable_glitch;         ///< Enable glitch effects
    bool enable_scanlines;      ///< Enable scanline effect
    uint8_t contrast;           ///< Display contrast
} cyber_ui_config_t;

/**
 * @brief UI handle
 */
typedef struct cyber_ui* cyber_ui_handle_t;

/**
 * @brief Initialize cyber UI
 *
 * @param config UI configuration
 * @param handle Pointer to store handle
 * @return esp_err_t
 */
esp_err_t cyber_ui_init(const cyber_ui_config_t *config, cyber_ui_handle_t *handle);

/**
 * @brief Deinitialize cyber UI
 *
 * @param handle UI handle
 * @return esp_err_t
 */
esp_err_t cyber_ui_deinit(cyber_ui_handle_t handle);

/**
 * @brief Show boot/splash screen
 *
 * @param handle UI handle
 * @return esp_err_t
 */
esp_err_t cyber_ui_show_boot(cyber_ui_handle_t handle);

/**
 * @brief Show warmup screen with countdown
 *
 * @param handle UI handle
 * @param seconds_left Seconds remaining
 * @param progress Progress 0-100
 * @return esp_err_t
 */
esp_err_t cyber_ui_show_warmup(cyber_ui_handle_t handle, int seconds_left, int progress);

/**
 * @brief Show main monitoring screen
 *
 * @param handle UI handle
 * @param ppm Current CO reading in ppm
 * @param level Current alert level
 * @return esp_err_t
 */
esp_err_t cyber_ui_show_main(cyber_ui_handle_t handle, float ppm, alert_level_t level);

/**
 * @brief Show alert screen
 *
 * @param handle UI handle
 * @param ppm Current CO reading
 * @param level Alert level
 * @return esp_err_t
 */
esp_err_t cyber_ui_show_alert(cyber_ui_handle_t handle, float ppm, alert_level_t level);

/**
 * @brief Set battery level indicator
 *
 * @param handle UI handle
 * @param percent Battery percentage 0-100
 * @return esp_err_t
 */
esp_err_t cyber_ui_set_battery(cyber_ui_handle_t handle, uint8_t percent);

/**
 * @brief Update UI animation frame
 *
 * Call this periodically (e.g., every 33ms) to update animations
 *
 * @param handle UI handle
 * @return esp_err_t
 */
esp_err_t cyber_ui_update(cyber_ui_handle_t handle);

/**
 * @brief Trigger glitch effect
 *
 * @param handle UI handle
 * @param intensity Intensity 0-255
 * @param duration_ms Duration in milliseconds
 * @return esp_err_t
 */
esp_err_t cyber_ui_trigger_glitch(cyber_ui_handle_t handle, uint8_t intensity, uint32_t duration_ms);

/**
 * @brief Enable/disable scanline effect
 *
 * @param handle UI handle
 * @param enable Enable flag
 * @return esp_err_t
 */
esp_err_t cyber_ui_set_scanlines(cyber_ui_handle_t handle, bool enable);

/**
 * @brief Get current screen type
 *
 * @param handle UI handle
 * @return cyber_screen_t
 */
cyber_screen_t cyber_ui_get_screen(cyber_ui_handle_t handle);

// =============================================================================
// Font declarations (defined in fonts/)
// =============================================================================

/**
 * @brief 5x7 pixel font for small text
 */
extern const uint8_t font_5x7[];
extern const uint8_t font_5x7_width;
extern const uint8_t font_5x7_height;

/**
 * @brief 8x16 pixel font for large text
 */
extern const uint8_t font_8x16[];
extern const uint8_t font_8x16_width;
extern const uint8_t font_8x16_height;

// =============================================================================
// Drawing helper functions
// =============================================================================

/**
 * @brief Draw text with 5x7 font
 */
void cyber_draw_text_small(cyber_ui_handle_t handle, int x, int y, const char *text);

/**
 * @brief Draw text with 8x16 font
 */
void cyber_draw_text_large(cyber_ui_handle_t handle, int x, int y, const char *text);

/**
 * @brief Draw a progress bar
 */
void cyber_draw_progress_bar(cyber_ui_handle_t handle, int x, int y, int width, int height, int percent);

/**
 * @brief Draw horizontal line with cyber style (dashed)
 */
void cyber_draw_hline(cyber_ui_handle_t handle, int x, int y, int width);

/**
 * @brief Draw vertical line with cyber style (dashed)
 */
void cyber_draw_vline(cyber_ui_handle_t handle, int x, int y, int height);

/**
 * @brief Draw cyber-style frame/border
 */
void cyber_draw_frame(cyber_ui_handle_t handle, int x, int y, int width, int height);

/**
 * @brief Draw filled rectangle
 */
void cyber_draw_filled_rect(cyber_ui_handle_t handle, int x, int y, int width, int height);

/**
 * @brief Draw battery indicator icon
 */
void cyber_draw_battery(cyber_ui_handle_t handle, int x, int y, uint8_t percent);

/**
 * @brief Draw radiation/hazard icon
 */
void cyber_draw_hazard_icon(cyber_ui_handle_t handle, int x, int y, int size);

/**
 * @brief Draw animated graph/waveform
 */
void cyber_draw_waveform(cyber_ui_handle_t handle, int x, int y, int width, int height,
                         const float *data, int data_len);

#ifdef __cplusplus
}
#endif
