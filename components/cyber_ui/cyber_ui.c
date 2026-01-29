/**
 * @file cyber_ui.c
 * @brief Cyberpunk-style UI implementation for transparent OLED
 */

#include "cyber_ui.h"
#include "ssd1309.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"

static const char *TAG = "CO_DISPLAY";

// Display dimensions (SSD1309 128x64)
#define DISPLAY_WIDTH   128
#define DISPLAY_HEIGHT  64

// History buffer for waveform (matches display width)
#define PPM_HISTORY_SIZE 128

// External font declarations
extern const uint8_t font_5x7[];
extern const uint8_t font_5x7_width;
extern const uint8_t font_5x7_height;
extern int font_5x7_get_index(char c);

extern const uint8_t font_8x16[];
extern const uint8_t font_8x16_width;
extern const uint8_t font_8x16_height;
extern int font_8x16_get_index(char c);

/**
 * @brief Internal UI context structure
 */
struct cyber_ui {
    ssd1309_handle_t display;
    cyber_screen_t current_screen;
    cyber_anim_state_t anim;

    // Settings
    bool enable_glitch;
    bool enable_scanlines;
    uint8_t contrast;

    // State
    uint8_t battery_percent;
    bool battery_low;
    bool battery_critical;
    float ppm_history[PPM_HISTORY_SIZE];
    int history_index;

    // Glitch effect
    uint32_t glitch_end_time;
    uint8_t glitch_intensity;
};

// =============================================================================
// Helper functions
// =============================================================================

static uint32_t get_tick_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static int random_range(int min, int max) {
    return min + (esp_random() % (max - min + 1));
}

// =============================================================================
// Font drawing
// =============================================================================

void cyber_draw_text_small(cyber_ui_handle_t handle, int x, int y, const char *text) {
    if (!handle || !handle->display || !text) return;

    int cursor_x = x;
    while (*text) {
        int idx = font_5x7_get_index(*text);
        const uint8_t *char_data = &font_5x7[idx * font_5x7_width];

        // Font is column-based: 5 bytes per char, each byte is a column, LSB is top row
        for (int col = 0; col < font_5x7_width; col++) {
            uint8_t column = char_data[col];
            for (int row = 0; row < font_5x7_height; row++) {
                if (column & (1 << row)) {
                    ssd1309_draw_pixel(handle->display, cursor_x + col, y + row, 1);
                }
            }
        }

        cursor_x += font_5x7_width + 1; // 1 pixel spacing
        text++;
    }
}

void cyber_draw_text_large(cyber_ui_handle_t handle, int x, int y, const char *text) {
    if (!handle || !handle->display || !text) return;

    int cursor_x = x;
    while (*text) {
        int idx = font_8x16_get_index(*text);
        const uint8_t *char_data = &font_8x16[idx * font_8x16_height];

        for (int row = 0; row < font_8x16_height; row++) {
            uint8_t line = char_data[row];
            for (int col = 0; col < font_8x16_width; col++) {
                if (line & (1 << col)) {
                    ssd1309_draw_pixel(handle->display, cursor_x + col, y + row, 1);
                }
            }
        }

        cursor_x += font_8x16_width + 1;
        text++;
    }
}

// =============================================================================
// Drawing primitives
// =============================================================================

void cyber_draw_hline(cyber_ui_handle_t handle, int x, int y, int width) {
    if (!handle || !handle->display) return;

    // Dashed line for cyber effect
    for (int i = 0; i < width; i++) {
        if ((i % 3) != 2) { // Skip every 3rd pixel
            ssd1309_draw_pixel(handle->display, x + i, y, 1);
        }
    }
}

void cyber_draw_vline(cyber_ui_handle_t handle, int x, int y, int height) {
    if (!handle || !handle->display) return;

    for (int i = 0; i < height; i++) {
        if ((i % 3) != 2) {
            ssd1309_draw_pixel(handle->display, x, y + i, 1);
        }
    }
}

void cyber_draw_frame(cyber_ui_handle_t handle, int x, int y, int width, int height) {
    if (!handle || !handle->display) return;

    // Top and bottom lines
    cyber_draw_hline(handle, x, y, width);
    cyber_draw_hline(handle, x, y + height - 1, width);

    // Left and right lines
    cyber_draw_vline(handle, x, y, height);
    cyber_draw_vline(handle, x + width - 1, y, height);

    // Corner accents (cyber style)
    ssd1309_draw_pixel(handle->display, x + 2, y + 2, 1);
    ssd1309_draw_pixel(handle->display, x + width - 3, y + 2, 1);
    ssd1309_draw_pixel(handle->display, x + 2, y + height - 3, 1);
    ssd1309_draw_pixel(handle->display, x + width - 3, y + height - 3, 1);
}

void cyber_draw_filled_rect(cyber_ui_handle_t handle, int x, int y, int width, int height) {
    if (!handle || !handle->display) return;

    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) {
            ssd1309_draw_pixel(handle->display, x + i, y + j, 1);
        }
    }
}

void cyber_draw_progress_bar(cyber_ui_handle_t handle, int x, int y, int width, int height, int percent) {
    if (!handle || !handle->display) return;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    // Frame
    cyber_draw_frame(handle, x, y, width, height);

    // Fill
    int fill_width = (width - 4) * percent / 100;
    for (int j = 2; j < height - 2; j++) {
        for (int i = 0; i < fill_width; i++) {
            // Striped pattern
            if ((i + j) % 4 < 2) {
                ssd1309_draw_pixel(handle->display, x + 2 + i, y + j, 1);
            }
        }
    }
}

void cyber_draw_battery(cyber_ui_handle_t handle, int x, int y, uint8_t percent) {
    if (!handle || !handle->display) return;

    // Draw percentage text LEFT of battery
    char pct_str[8];
    snprintf(pct_str, sizeof(pct_str), "%d%%", percent);
    int text_width = strlen(pct_str) * 6;  // 5x7 font + 1px spacing
    cyber_draw_text_small(handle, x - text_width - 2, y, pct_str);

    // Battery outline (16x7 pixels)
    int width = 16;
    int height = 7;

    // Top and bottom
    for (int i = 0; i < width; i++) {
        ssd1309_draw_pixel(handle->display, x + i, y, 1);
        ssd1309_draw_pixel(handle->display, x + i, y + height - 1, 1);
    }
    // Left and right sides
    for (int i = 0; i < height; i++) {
        ssd1309_draw_pixel(handle->display, x, y + i, 1);
        ssd1309_draw_pixel(handle->display, x + width - 1, y + i, 1);
    }
    // Positive terminal (nub)
    for (int i = 2; i < 5; i++) {
        ssd1309_draw_pixel(handle->display, x + width, y + i, 1);
        ssd1309_draw_pixel(handle->display, x + width + 1, y + i, 1);
    }

    // Fill based on percentage
    int fill_width = ((width - 4) * percent) / 100;
    if (percent > 0 && fill_width == 0) fill_width = 1;

    for (int i = 0; i < fill_width; i++) {
        for (int j = 2; j < height - 2; j++) {
            ssd1309_draw_pixel(handle->display, x + 2 + i, y + j, 1);
        }
    }
}

void cyber_draw_hazard_icon(cyber_ui_handle_t handle, int x, int y, int size) {
    if (!handle || !handle->display) return;

    // Simple radiation hazard triangle
    int half = size / 2;

    // Draw triangle outline
    for (int i = 0; i <= half; i++) {
        ssd1309_draw_pixel(handle->display, x + half - i, y + size - 1 - i * 2 / size * size, 1);
        ssd1309_draw_pixel(handle->display, x + half + i, y + size - 1 - i * 2 / size * size, 1);
    }

    // Draw exclamation mark in center
    for (int i = 2; i < size - 4; i++) {
        ssd1309_draw_pixel(handle->display, x + half, y + i, 1);
    }
    ssd1309_draw_pixel(handle->display, x + half, y + size - 3, 1);
}

void cyber_draw_waveform(cyber_ui_handle_t handle, int x, int y, int width, int height,
                         const float *data, int data_len) {
    if (!handle || !handle->display || !data) return;

    // Find max value for scaling
    float max_val = 1.0f;
    for (int i = 0; i < data_len; i++) {
        if (data[i] > max_val) max_val = data[i];
    }

    // Draw waveform
    int step = data_len > width ? data_len / width : 1;
    int prev_y = y + height - 1;

    for (int i = 0; i < width && i * step < data_len; i++) {
        int idx = i * step;
        int bar_height = (int)((data[idx] / max_val) * (height - 2));
        int curr_y = y + height - 1 - bar_height;

        // Draw vertical bar
        for (int j = curr_y; j < y + height; j++) {
            ssd1309_draw_pixel(handle->display, x + i, j, 1);
        }

        // Connect with previous point
        if (i > 0) {
            int min_y = (prev_y < curr_y) ? prev_y : curr_y;
            int max_y = (prev_y > curr_y) ? prev_y : curr_y;
            for (int j = min_y; j <= max_y; j++) {
                ssd1309_draw_pixel(handle->display, x + i, j, 1);
            }
        }
        prev_y = curr_y;
    }
}

// =============================================================================
// Glitch and scanline effects
// =============================================================================

static void apply_glitch_effect(cyber_ui_handle_t handle) {
    if (!handle->anim.glitch_active && !handle->enable_glitch) return;

    uint32_t now = get_tick_ms();
    if (now > handle->glitch_end_time) {
        handle->anim.glitch_active = false;
        return;
    }

    // Random horizontal displacement for some lines
    for (int i = 0; i < 3; i++) {
        int line = random_range(0, DISPLAY_HEIGHT - 1);
        int offset = random_range(-handle->glitch_intensity / 32, handle->glitch_intensity / 32);

        // Shift line (simplified - just draw some noise)
        for (int x = 0; x < abs(offset); x++) {
            int px = (offset > 0) ? x : DISPLAY_WIDTH - 1 - x;
            ssd1309_draw_pixel(handle->display, px, line, random_range(0, 1));
        }
    }

    // Random noise pixels
    int noise_count = handle->glitch_intensity / 8;
    for (int i = 0; i < noise_count; i++) {
        int px = random_range(0, DISPLAY_WIDTH - 1);
        int py = random_range(0, DISPLAY_HEIGHT - 1);
        ssd1309_draw_pixel(handle->display, px, py, 1);
    }
}

static void apply_scanlines(cyber_ui_handle_t handle) {
    if (!handle->enable_scanlines) return;

    // Dim every other line for CRT effect
    for (int y = 0; y < DISPLAY_HEIGHT; y += 2) {
        for (int x = 0; x < DISPLAY_WIDTH; x += 4) {
            ssd1309_draw_pixel(handle->display, x, y, 0);
        }
    }

    // Moving scanline
    handle->anim.scanline_pos = (handle->anim.scanline_pos + 1) % DISPLAY_HEIGHT;
    for (int x = 0; x < DISPLAY_WIDTH; x += 2) {
        ssd1309_draw_pixel(handle->display, x, handle->anim.scanline_pos, 0);
    }
}

// =============================================================================
// Screen rendering
// =============================================================================

static void render_boot_screen(cyber_ui_handle_t handle) {
    ssd1309_clear(handle->display);

    // Cyber frame
    cyber_draw_frame(handle, 0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);

    // Title: CO SENSOR
    cyber_draw_text_large(handle, 20, 8, "CO");
    cyber_draw_text_small(handle, 50, 12, "SENSOR");

    // Version/model
    cyber_draw_text_small(handle, 25, 30, "MODEL MK-010Y");
    cyber_draw_text_small(handle, 11, 43, "INITIALIZING");

    // Animated dots based on frame
    int dots = (handle->anim.frame_count / 10) % 4;
    char dot_str[5] = "    ";
    for (int i = 0; i < dots; i++) dot_str[i] = '.';
    cyber_draw_text_small(handle, 85, 43, dot_str);

    // Bottom decoration
    cyber_draw_hline(handle, 10, 55, 108);
}

static void render_warmup_screen(cyber_ui_handle_t handle, int seconds_left, int progress) {
    ssd1309_clear(handle->display);

    // Frame
    cyber_draw_frame(handle, 0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);

    // Title
    cyber_draw_text_small(handle, 35, 5, "WARMUP");

    // Countdown
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d", seconds_left);
    cyber_draw_text_large(handle, 48, 18, buf);
    cyber_draw_text_small(handle, 56, 36, "SEC");

    // Progress bar
    cyber_draw_progress_bar(handle, 10, 48, 108, 10, progress);

    // Sensor icon (simplified thermometer)
    ssd1309_draw_pixel(handle->display, 6, 20, 1);
    ssd1309_draw_pixel(handle->display, 6, 22, 1);
    ssd1309_draw_pixel(handle->display, 6, 24, 1);
    ssd1309_draw_pixel(handle->display, 6, 26, 1);
}

static void render_main_screen(cyber_ui_handle_t handle, float ppm, alert_level_t level) {
    ssd1309_clear(handle->display);

    // Top status bar
    cyber_draw_hline(handle, 0, 10, DISPLAY_WIDTH);

    // Battery indicator (moved left to fit percentage text)
    cyber_draw_battery(handle, 100, 1, handle->battery_percent);

    // Level indicator
    const char *level_str;
    switch (level) {
        case ALERT_SAFE:     level_str = "SAFE"; break;
        case ALERT_LOW:      level_str = "LOW"; break;
        case ALERT_MEDIUM:   level_str = "MED"; break;
        case ALERT_HIGH:     level_str = "HIGH"; break;
        case ALERT_CRITICAL: level_str = "CRIT"; break;
        default:             level_str = "---"; break;
    }
    cyber_draw_text_small(handle, 2, 2, level_str);

    // Main PPM display (with 1 decimal place)
    char ppm_str[16];
    if (ppm < 100) {
        snprintf(ppm_str, sizeof(ppm_str), "%.1f", ppm);
    } else {
        snprintf(ppm_str, sizeof(ppm_str), "%.0f", ppm);  // No decimal for large values
    }
    cyber_draw_text_large(handle, 50, 14, ppm_str);  // Shifted right
    cyber_draw_text_small(handle, 92, 22, "PPM");

    // CO label
    cyber_draw_text_small(handle, 2, 22, "CO:");

    // LETHAL warning at >= 400 ppm (blinking inverted)
    if (ppm >= 400) {
        const char *death_text = "DEATH";
        int cursor_x = 5;
        int y = 15;
        bool inverted = (handle->anim.frame_count % 10) < 5;  // Fast blink

        if (inverted) {
            // Draw inverted: white box with black text
            cyber_draw_filled_rect(handle, 2, 12, 50, 18);
            for (const char *p = death_text; *p; p++) {
                int idx = font_8x16_get_index(*p);
                const uint8_t *char_data = &font_8x16[idx * font_8x16_height];
                for (int row = 0; row < font_8x16_height; row++) {
                    uint8_t line = char_data[row];
                    for (int col = 0; col < font_8x16_width; col++) {
                        if (line & (1 << col)) {
                            ssd1309_draw_pixel(handle->display, cursor_x + col, y + row, 0);
                        }
                    }
                }
                cursor_x += font_8x16_width + 1;
            }
        } else {
            // Draw normal: white text on black
            cyber_draw_text_large(handle, cursor_x, y, death_text);
        }
    }

    // Waveform area
    cyber_draw_frame(handle, 0, 35, DISPLAY_WIDTH, 29);
    cyber_draw_waveform(handle, 2, 37, DISPLAY_WIDTH - 4, 25,
                        handle->ppm_history, PPM_HISTORY_SIZE);

    // Blinking indicator for dangerous levels
    if (level >= ALERT_HIGH && (handle->anim.frame_count % 20) < 10) {
        cyber_draw_hazard_icon(handle, 100, 14, 12);
    }

    // Low battery warning (blinking)
    if (handle->battery_low && (handle->anim.frame_count % 30) < 20) {
        if (handle->battery_critical) {
            // Critical - faster blink, more prominent
            if ((handle->anim.frame_count % 15) < 10) {
                cyber_draw_text_small(handle, 40, 2, "LOW BAT!");
            }
        } else {
            // Low - slower blink
            cyber_draw_text_small(handle, 45, 2, "LOW BAT");
        }
    }
}

static void render_alert_screen(cyber_ui_handle_t handle, float ppm, alert_level_t level) {
    ssd1309_clear(handle->display);

    // Flashing border effect
    if ((handle->anim.frame_count % 10) < 5) {
        // Thick border
        for (int i = 0; i < 3; i++) {
            cyber_draw_frame(handle, i, i, DISPLAY_WIDTH - 2*i, DISPLAY_HEIGHT - 2*i);
        }
    }

    // DANGER / WARNING text
    const char *warn_text;
    if (level == ALERT_CRITICAL) {
        warn_text = "!! DANGER !!";
    } else if (level == ALERT_HIGH) {
        warn_text = "! WARNING !";
    } else {
        warn_text = "CAUTION";
    }
    cyber_draw_text_small(handle, (DISPLAY_WIDTH - strlen(warn_text) * 6) / 2, 5, warn_text);

    // Large PPM value (whole numbers for alert screens)
    char ppm_str[16];
    snprintf(ppm_str, sizeof(ppm_str), "%.0f", ppm);

    // Dynamic positioning based on digit count
    int ppm_len = strlen(ppm_str);
    int ppm_x = (ppm_len >= 4) ? 30 : 45;
    int label_x = ppm_x + ppm_len * 9 + 5;

    cyber_draw_text_large(handle, ppm_x, 20, ppm_str);
    cyber_draw_text_large(handle, label_x, 20, "PPM");

    // DEATH warning at >= 400 ppm (blinking)
    if (ppm >= 400 && (handle->anim.frame_count % 8) < 4) {
        cyber_draw_text_small(handle, 42, 55, "!! LETHAL !!");
    }

    // Level indicator with blinking
    const char *level_text;
    switch (level) {
        case ALERT_MEDIUM:   level_text = "ELEVATED CO"; break;
        case ALERT_HIGH:     level_text = "HIGH CO LEVEL"; break;
        case ALERT_CRITICAL: level_text = "EVACUATE NOW"; break;
        default:             level_text = "CO DETECTED"; break;
    }

    if ((handle->anim.frame_count % 16) < 12) {
        int text_x = (DISPLAY_WIDTH - strlen(level_text) * 6) / 2;
        cyber_draw_text_small(handle, text_x, 42, level_text);
    }

    // Hazard icons
    cyber_draw_hazard_icon(handle, 5, 18, 16);
    cyber_draw_hazard_icon(handle, DISPLAY_WIDTH - 21, 18, 16);

    // Auto-trigger glitch on critical
    if (level == ALERT_CRITICAL && (handle->anim.frame_count % 30) == 0) {
        cyber_ui_trigger_glitch(handle, 150, 100);
    }

    // Low battery indicator in corner
    if (handle->battery_low) {
        cyber_draw_battery(handle, 100, 48, handle->battery_percent);
        if (handle->battery_critical && (handle->anim.frame_count % 10) < 5) {
            cyber_draw_text_small(handle, 85, 52, "!");
        }
    }
}

// =============================================================================
// Public API
// =============================================================================

esp_err_t cyber_ui_init(const cyber_ui_config_t *config, cyber_ui_handle_t *handle) {
    if (!config || !config->display || !handle) {
        return ESP_ERR_INVALID_ARG;
    }

    struct cyber_ui *ui = calloc(1, sizeof(struct cyber_ui));
    if (!ui) {
        return ESP_ERR_NO_MEM;
    }

    ui->display = config->display;
    ui->enable_glitch = config->enable_glitch;
    ui->enable_scanlines = config->enable_scanlines;
    ui->contrast = config->contrast;
    ui->current_screen = CYBER_SCREEN_BOOT;
    ui->battery_percent = 100;
    ui->history_index = 0;

    memset(ui->ppm_history, 0, sizeof(ui->ppm_history));
    memset(&ui->anim, 0, sizeof(ui->anim));

    ESP_LOGI(TAG, "Cyber UI initialized");

    *handle = ui;
    return ESP_OK;
}

esp_err_t cyber_ui_deinit(cyber_ui_handle_t handle) {
    if (!handle) {
        return ESP_ERR_INVALID_ARG;
    }

    free(handle);
    ESP_LOGI(TAG, "Cyber UI deinitialized");
    return ESP_OK;
}

esp_err_t cyber_ui_show_boot(cyber_ui_handle_t handle) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->current_screen = CYBER_SCREEN_BOOT;
    render_boot_screen(handle);

    apply_glitch_effect(handle);
    apply_scanlines(handle);

    ssd1309_update(handle->display);
    return ESP_OK;
}

esp_err_t cyber_ui_show_warmup(cyber_ui_handle_t handle, int seconds_left, int progress) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->current_screen = CYBER_SCREEN_WARMUP;
    render_warmup_screen(handle, seconds_left, progress);

    apply_glitch_effect(handle);
    apply_scanlines(handle);

    ssd1309_update(handle->display);
    return ESP_OK;
}

esp_err_t cyber_ui_show_main(cyber_ui_handle_t handle, float ppm, alert_level_t level) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    // Update history
    handle->ppm_history[handle->history_index] = ppm;
    handle->history_index = (handle->history_index + 1) % PPM_HISTORY_SIZE;

    handle->current_screen = CYBER_SCREEN_MAIN;
    render_main_screen(handle, ppm, level);

    apply_glitch_effect(handle);
    apply_scanlines(handle);

    ssd1309_update(handle->display);
    return ESP_OK;
}

esp_err_t cyber_ui_show_alert(cyber_ui_handle_t handle, float ppm, alert_level_t level) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->current_screen = CYBER_SCREEN_ALERT;
    render_alert_screen(handle, ppm, level);

    apply_glitch_effect(handle);
    apply_scanlines(handle);

    ssd1309_update(handle->display);
    return ESP_OK;
}

esp_err_t cyber_ui_set_battery(cyber_ui_handle_t handle, uint8_t percent) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->battery_percent = (percent > 100) ? 100 : percent;
    handle->battery_low = (percent <= 20);
    handle->battery_critical = (percent <= 10);
    return ESP_OK;
}

esp_err_t cyber_ui_update(cyber_ui_handle_t handle) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->anim.frame_count++;

    // Check if glitch should end
    if (handle->anim.glitch_active && get_tick_ms() > handle->glitch_end_time) {
        handle->anim.glitch_active = false;
    }

    return ESP_OK;
}

esp_err_t cyber_ui_trigger_glitch(cyber_ui_handle_t handle, uint8_t intensity, uint32_t duration_ms) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->anim.glitch_active = true;
    handle->anim.glitch_intensity = intensity;
    handle->glitch_end_time = get_tick_ms() + duration_ms;
    handle->glitch_intensity = intensity;

    ESP_LOGD(TAG, "Glitch triggered: intensity=%d, duration=%lu", intensity, duration_ms);
    return ESP_OK;
}

esp_err_t cyber_ui_set_scanlines(cyber_ui_handle_t handle, bool enable) {
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->enable_scanlines = enable;
    return ESP_OK;
}

cyber_screen_t cyber_ui_get_screen(cyber_ui_handle_t handle) {
    if (!handle) return CYBER_SCREEN_BOOT;
    return handle->current_screen;
}
