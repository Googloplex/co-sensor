/**
 * @file led_effects.c
 * @brief WS2812 LED effects controller implementation
 */

#include "led_effects.h"
#include <stdlib.h>
#include <math.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "led_strip.h"

static const char *TAG = "LED_FX";

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

struct led_effects_handle {
    led_effects_config_t config;
    led_strip_handle_t strip;
    led_effect_mode_t mode;
    led_color_t color;
    uint32_t period_ms;
    uint8_t brightness;
    int64_t start_time_us;
    bool state;  // For strobe toggle
};

// =============================================================================
// Static helpers
// =============================================================================

static uint8_t scale_brightness(uint8_t value, uint8_t brightness)
{
    return (uint8_t)(((uint16_t)value * brightness) / 255);
}

static void apply_color(led_effects_handle_t handle, led_color_t color, float intensity)
{
    uint8_t r = scale_brightness(color.r, handle->brightness);
    uint8_t g = scale_brightness(color.g, handle->brightness);
    uint8_t b = scale_brightness(color.b, handle->brightness);

    r = (uint8_t)(r * intensity);
    g = (uint8_t)(g * intensity);
    b = (uint8_t)(b * intensity);

    for (int i = 0; i < handle->config.led_count; i++) {
        led_strip_set_pixel(handle->strip, i, r, g, b);
    }
    led_strip_refresh(handle->strip);
}

static float get_phase(led_effects_handle_t handle)
{
    int64_t elapsed_us = esp_timer_get_time() - handle->start_time_us;
    float elapsed_ms = (float)elapsed_us / 1000.0f;
    float phase = fmodf(elapsed_ms, (float)handle->period_ms) / (float)handle->period_ms;
    return phase;
}

// =============================================================================
// Public API
// =============================================================================

esp_err_t led_effects_init(const led_effects_config_t *config, led_effects_handle_t *handle)
{
    struct led_effects_handle *h = calloc(1, sizeof(struct led_effects_handle));
    if (!h) {
        ESP_LOGE(TAG, "Failed to allocate memory");
        return ESP_ERR_NO_MEM;
    }

    h->config = *config;
    h->mode = LED_MODE_OFF;
    h->color = LED_COLOR_GREEN;
    h->period_ms = 2000;
    h->brightness = config->max_brightness;
    h->start_time_us = esp_timer_get_time();

    // Configure LED strip
    led_strip_config_t strip_config = {
        .strip_gpio_num = config->gpio,
        .max_leds = config->led_count,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };

    // ESP32-S3 RMT configuration
    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000, // 10MHz
        .mem_block_symbols = 64,           // Enough for 1 LED
        .flags.with_dma = false,           // DMA not needed for 1 LED
    };

    esp_err_t ret = led_strip_new_rmt_device(&strip_config, &rmt_config, &h->strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LED strip init failed: %s", esp_err_to_name(ret));
        free(h);
        return ret;
    }

    led_strip_clear(h->strip);

    ESP_LOGI(TAG, "LED initialized on GPIO%d", config->gpio);

    *handle = h;
    return ESP_OK;
}

esp_err_t led_effects_deinit(led_effects_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    led_strip_clear(handle->strip);
    led_strip_del(handle->strip);
    free(handle);

    return ESP_OK;
}

esp_err_t led_effects_set_mode(led_effects_handle_t handle, led_effect_mode_t mode)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    if (handle->mode != mode) {
        handle->mode = mode;
        handle->start_time_us = esp_timer_get_time();
        handle->state = false;

        if (mode == LED_MODE_OFF) {
            led_strip_clear(handle->strip);
        }
    }

    return ESP_OK;
}

led_effect_mode_t led_effects_get_mode(led_effects_handle_t handle)
{
    return handle ? handle->mode : LED_MODE_OFF;
}

esp_err_t led_effects_set_color(led_effects_handle_t handle, uint8_t r, uint8_t g, uint8_t b)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->color.r = r;
    handle->color.g = g;
    handle->color.b = b;
    return ESP_OK;
}

esp_err_t led_effects_set_color_struct(led_effects_handle_t handle, led_color_t color)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->color = color;
    return ESP_OK;
}

led_color_t led_effects_get_color(led_effects_handle_t handle)
{
    return handle ? handle->color : LED_COLOR_OFF;
}

esp_err_t led_effects_set_speed(led_effects_handle_t handle, uint32_t period_ms)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    if (period_ms < 10) period_ms = 10;

    handle->period_ms = period_ms;
    return ESP_OK;
}

esp_err_t led_effects_set_brightness(led_effects_handle_t handle, uint8_t brightness)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->brightness = brightness;
    return ESP_OK;
}

esp_err_t led_effects_update(led_effects_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    float intensity = 0;
    float phase;

    switch (handle->mode) {
        case LED_MODE_OFF:
            led_strip_clear(handle->strip);
            return ESP_OK;

        case LED_MODE_SOLID:
            intensity = 1.0f;
            break;

        case LED_MODE_BREATHE:
            // Smooth sine wave breathing
            phase = get_phase(handle);
            intensity = (sinf(phase * 2.0f * M_PI) + 1.0f) / 2.0f;
            // Make the minimum brightness 10% for visible "breathing"
            intensity = 0.1f + intensity * 0.9f;
            break;

        case LED_MODE_PULSE:
            // Sharper pulse
            phase = get_phase(handle);
            if (phase < 0.3f) {
                intensity = phase / 0.3f;
            } else if (phase < 0.5f) {
                intensity = 1.0f;
            } else {
                intensity = 1.0f - ((phase - 0.5f) / 0.5f);
            }
            break;

        case LED_MODE_STROBE:
            // Fast on/off toggle
            phase = get_phase(handle);
            intensity = (phase < 0.5f) ? 1.0f : 0.0f;
            break;

        case LED_MODE_FADE_IN:
            phase = get_phase(handle);
            intensity = phase;
            if (phase >= 0.99f) {
                handle->mode = LED_MODE_SOLID;
            }
            break;

        case LED_MODE_FADE_OUT:
            phase = get_phase(handle);
            intensity = 1.0f - phase;
            if (phase >= 0.99f) {
                handle->mode = LED_MODE_OFF;
            }
            break;
    }

    apply_color(handle, handle->color, intensity);
    return ESP_OK;
}

esp_err_t led_effects_set_raw(led_effects_handle_t handle, led_color_t color)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    uint8_t r = scale_brightness(color.r, handle->brightness);
    uint8_t g = scale_brightness(color.g, handle->brightness);
    uint8_t b = scale_brightness(color.b, handle->brightness);

    for (int i = 0; i < handle->config.led_count; i++) {
        led_strip_set_pixel(handle->strip, i, r, g, b);
    }

    return led_strip_refresh(handle->strip);
}
