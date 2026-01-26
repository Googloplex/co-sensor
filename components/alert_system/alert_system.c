/**
 * @file alert_system.c
 * @brief Alert level management system implementation
 */

#include "alert_system.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"

static const char *TAG = "CO_ALERT";

// Alert level configurations
static const alert_level_info_t level_info[ALERT_LEVEL_COUNT] = {
    [ALERT_SAFE] = {
        .name = "SAFE",
        .led_color = {0, 255, 0},       // Green
        .led_mode = LED_MODE_BREATHE,
        .led_period_ms = 4000,          // Slow breathing
        .geiger_rate = 0.0f             // Silent
    },
    [ALERT_LOW] = {
        .name = "LOW",
        .led_color = {255, 200, 0},     // Yellow
        .led_mode = LED_MODE_PULSE,
        .led_period_ms = 2000,
        .geiger_rate = 0.5f             // Occasional clicks
    },
    [ALERT_MEDIUM] = {
        .name = "MEDIUM",
        .led_color = {255, 100, 0},     // Orange
        .led_mode = LED_MODE_PULSE,
        .led_period_ms = 1000,
        .geiger_rate = 3.0f             // Regular clicks
    },
    [ALERT_HIGH] = {
        .name = "HIGH",
        .led_color = {255, 0, 0},       // Red
        .led_mode = LED_MODE_PULSE,
        .led_period_ms = 500,
        .geiger_rate = 15.0f            // Rapid clicks
    },
    [ALERT_CRITICAL] = {
        .name = "CRITICAL",
        .led_color = {255, 0, 0},       // Red
        .led_mode = LED_MODE_STROBE,
        .led_period_ms = 100,           // Fast strobe
        .geiger_rate = 50.0f            // Near-continuous
    },
    [ALERT_WARMUP] = {
        .name = "WARMUP",
        .led_color = {0, 100, 255},     // Blue
        .led_mode = LED_MODE_BREATHE,
        .led_period_ms = 2000,
        .geiger_rate = 0.0f             // Silent
    }
};

struct alert_handle {
    alert_config_t config;
    alert_level_t current_level;
    alert_level_t last_level;
    float last_ppm;
};

// =============================================================================
// Static helpers
// =============================================================================

static alert_level_t calculate_level(alert_handle_t handle, float ppm)
{
    // Apply hysteresis when moving down levels
    float hyst = handle->config.hysteresis_ppm;
    float effective_ppm = ppm;

    if (ppm < handle->last_ppm) {
        effective_ppm = ppm + hyst;
    }

    if (effective_ppm >= handle->config.threshold_critical) {
        return ALERT_CRITICAL;
    } else if (effective_ppm >= handle->config.threshold_high) {
        return ALERT_HIGH;
    } else if (effective_ppm >= handle->config.threshold_medium) {
        return ALERT_MEDIUM;
    } else if (effective_ppm >= handle->config.threshold_low) {
        return ALERT_LOW;
    }

    return ALERT_SAFE;
}

// =============================================================================
// Public API
// =============================================================================

esp_err_t alert_init(const alert_config_t *config, alert_handle_t *handle)
{
    if (!config || !handle) {
        return ESP_ERR_INVALID_ARG;
    }

    struct alert_handle *h = calloc(1, sizeof(struct alert_handle));
    if (!h) return ESP_ERR_NO_MEM;

    h->config = *config;
    h->current_level = ALERT_SAFE;
    h->last_level = ALERT_SAFE;
    h->last_ppm = 0;

    ESP_LOGI(TAG, "Alert system initialized (thresholds: %.0f/%.0f/%.0f/%.0f ppm)",
             config->threshold_low,
             config->threshold_medium,
             config->threshold_high,
             config->threshold_critical);

    *handle = h;
    return ESP_OK;
}

esp_err_t alert_deinit(alert_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    free(handle);
    return ESP_OK;
}

bool alert_update(alert_handle_t handle, float ppm)
{
    if (!handle) return false;

    alert_level_t new_level = calculate_level(handle, ppm);

    handle->last_ppm = ppm;

    if (new_level != handle->current_level) {
        alert_level_t old_level = handle->current_level;
        handle->last_level = old_level;
        handle->current_level = new_level;

        ESP_LOGI(TAG, "Level changed: %s -> %s (%.1f ppm)",
                 level_info[old_level].name,
                 level_info[new_level].name,
                 ppm);

        // Call callback if configured
        if (handle->config.on_level_changed) {
            handle->config.on_level_changed(old_level, new_level, handle->config.user_data);
        }

        return true;
    }

    return false;
}

alert_level_t alert_get_level(alert_handle_t handle, float ppm)
{
    if (!handle) return ALERT_SAFE;

    // Calculate level without hysteresis for simple lookup
    if (ppm >= handle->config.threshold_critical) {
        return ALERT_CRITICAL;
    } else if (ppm >= handle->config.threshold_high) {
        return ALERT_HIGH;
    } else if (ppm >= handle->config.threshold_medium) {
        return ALERT_MEDIUM;
    } else if (ppm >= handle->config.threshold_low) {
        return ALERT_LOW;
    }

    return ALERT_SAFE;
}

alert_level_t alert_get_current_level(alert_handle_t handle)
{
    return handle ? handle->current_level : ALERT_SAFE;
}

const alert_level_info_t *alert_get_level_info(alert_level_t level)
{
    if (level >= ALERT_LEVEL_COUNT) {
        level = ALERT_SAFE;
    }
    return &level_info[level];
}

const char *alert_get_level_name(alert_level_t level)
{
    const alert_level_info_t *info = alert_get_level_info(level);
    return info->name;
}

bool alert_is_dangerous(alert_level_t level)
{
    return (level == ALERT_HIGH || level == ALERT_CRITICAL);
}
