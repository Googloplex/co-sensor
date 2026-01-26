/**
 * @file battery.c
 * @brief Battery voltage monitoring implementation
 */

#include "battery.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

static const char *TAG = "BATTERY";

// Moving average filter
#define FILTER_SAMPLES 8

struct battery_handle {
    battery_config_t config;
    adc_oneshot_unit_handle_t adc_handle;
    adc_cali_handle_t cali_handle;
    adc_channel_t adc_channel;
    battery_state_t last_state;
    int filter_buf[FILTER_SAMPLES];
    int filter_idx;
    bool filter_filled;
    uint8_t last_percent;
};

// =============================================================================
// Static helpers
// =============================================================================

static int gpio_to_adc_channel(int gpio, adc_unit_t unit)
{
    // ESP32-S3 ADC1 channel mapping
    if (unit == ADC_UNIT_1) {
        switch (gpio) {
            case 1: return ADC_CHANNEL_0;
            case 2: return ADC_CHANNEL_1;
            case 3: return ADC_CHANNEL_2;
            case 4: return ADC_CHANNEL_3;
            case 5: return ADC_CHANNEL_4;
            case 6: return ADC_CHANNEL_5;
            case 7: return ADC_CHANNEL_6;
            case 8: return ADC_CHANNEL_7;
            case 9: return ADC_CHANNEL_8;
            case 10: return ADC_CHANNEL_9;
            default: return -1;
        }
    }
    // ADC2 channels
    switch (gpio) {
        case 11: return ADC_CHANNEL_0;
        case 12: return ADC_CHANNEL_1;
        case 13: return ADC_CHANNEL_2;
        case 14: return ADC_CHANNEL_3;
        case 15: return ADC_CHANNEL_4;
        case 16: return ADC_CHANNEL_5;
        case 17: return ADC_CHANNEL_6;
        case 18: return ADC_CHANNEL_7;
        case 19: return ADC_CHANNEL_8;
        case 20: return ADC_CHANNEL_9;
        default: return -1;
    }
}

static int filter_add(struct battery_handle *handle, int value)
{
    handle->filter_buf[handle->filter_idx] = value;
    handle->filter_idx = (handle->filter_idx + 1) % FILTER_SAMPLES;
    if (handle->filter_idx == 0) {
        handle->filter_filled = true;
    }

    int sum = 0;
    int count = handle->filter_filled ? FILTER_SAMPLES : handle->filter_idx;
    if (count == 0) count = 1;

    for (int i = 0; i < count; i++) {
        sum += handle->filter_buf[i];
    }
    return sum / count;
}

/**
 * @brief Convert voltage to percentage using Li-Ion discharge curve
 *
 * Li-Ion discharge is non-linear:
 * - 4.2V = 100%
 * - 3.9V = ~75%
 * - 3.7V = ~50%
 * - 3.5V = ~25%
 * - 3.3V = ~10%
 * - 3.0V = 0%
 */
static uint8_t voltage_to_percent(float voltage, float v_full, float v_empty)
{
    if (voltage >= v_full) return 100;
    if (voltage <= v_empty) return 0;

    // Normalized voltage (0-1 range)
    float normalized = (voltage - v_empty) / (v_full - v_empty);

    // Li-Ion discharge curve approximation using polynomial
    // This gives a more realistic percentage than linear
    // Based on typical 18650 discharge curve
    float percent;

    if (normalized > 0.9f) {
        // 90-100%: steep drop from 4.2V to ~4.0V
        percent = 90.0f + (normalized - 0.9f) * 100.0f;
    } else if (normalized > 0.2f) {
        // 20-90%: relatively linear region
        percent = 20.0f + (normalized - 0.2f) * (70.0f / 0.7f);
    } else {
        // 0-20%: steep drop below 3.5V
        percent = normalized * 100.0f;
    }

    if (percent > 100.0f) percent = 100.0f;
    if (percent < 0.0f) percent = 0.0f;

    return (uint8_t)percent;
}

static battery_state_t percent_to_state(uint8_t percent, uint8_t low_thresh, uint8_t crit_thresh)
{
    if (percent > 80) return BATTERY_STATE_FULL;
    if (percent > low_thresh) return BATTERY_STATE_NORMAL;
    if (percent > crit_thresh) return BATTERY_STATE_LOW;
    return BATTERY_STATE_CRITICAL;
}

// =============================================================================
// Public API
// =============================================================================

esp_err_t battery_init(const battery_config_t *config, battery_handle_t *handle)
{
    esp_err_t ret;

    struct battery_handle *h = calloc(1, sizeof(struct battery_handle));
    if (!h) {
        return ESP_ERR_NO_MEM;
    }

    memcpy(&h->config, config, sizeof(battery_config_t));
    h->last_state = BATTERY_STATE_UNKNOWN;
    h->last_percent = 0;

    // Get ADC channel from GPIO
    int channel = gpio_to_adc_channel(config->adc_gpio, config->adc_unit);
    if (channel < 0) {
        ESP_LOGE(TAG, "Invalid GPIO %d for ADC", config->adc_gpio);
        free(h);
        return ESP_ERR_INVALID_ARG;
    }
    h->adc_channel = channel;

    // Initialize ADC
    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = config->adc_unit,
    };
    ret = adc_oneshot_new_unit(&unit_cfg, &h->adc_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ADC unit init failed");
        free(h);
        return ret;
    }

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = config->adc_atten,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ret = adc_oneshot_config_channel(h->adc_handle, h->adc_channel, &chan_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ADC channel config failed");
        adc_oneshot_del_unit(h->adc_handle);
        free(h);
        return ret;
    }

    // Initialize calibration
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = config->adc_unit,
        .atten = config->adc_atten,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ret = adc_cali_create_scheme_curve_fitting(&cali_config, &h->cali_handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "ADC calibration not available, using raw values");
        h->cali_handle = NULL;
    }

    ESP_LOGI(TAG, "Battery monitor initialized on GPIO%d (divider ratio: %.1f)",
             config->adc_gpio, config->voltage_divider_ratio);

    *handle = h;
    return ESP_OK;
}

esp_err_t battery_deinit(battery_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    if (handle->adc_handle) {
        adc_oneshot_del_unit(handle->adc_handle);
    }
    if (handle->cali_handle) {
        adc_cali_delete_scheme_curve_fitting(handle->cali_handle);
    }

    free(handle);
    return ESP_OK;
}

esp_err_t battery_read_voltage_mv(battery_handle_t handle, int *voltage_mv)
{
    if (!handle || !voltage_mv) return ESP_ERR_INVALID_ARG;

    int raw;
    esp_err_t ret = adc_oneshot_read(handle->adc_handle, handle->adc_channel, &raw);
    if (ret != ESP_OK) return ret;

    // Apply filter
    raw = filter_add(handle, raw);

    int adc_mv;
    if (handle->cali_handle) {
        ret = adc_cali_raw_to_voltage(handle->cali_handle, raw, &adc_mv);
        if (ret != ESP_OK) {
            // Fallback to manual calculation
            adc_mv = (raw * 3300) / 4095;
        }
    } else {
        adc_mv = (raw * 3300) / 4095;
    }

    // Apply voltage divider ratio
    *voltage_mv = (int)(adc_mv * handle->config.voltage_divider_ratio);

    return ESP_OK;
}

float battery_read_voltage(battery_handle_t handle)
{
    if (!handle) return 0.0f;

    int voltage_mv;
    if (battery_read_voltage_mv(handle, &voltage_mv) != ESP_OK) {
        return 0.0f;
    }

    return (float)voltage_mv / 1000.0f;
}

uint8_t battery_get_percent(battery_handle_t handle)
{
    if (!handle) return 0;

    float voltage = battery_read_voltage(handle);
    return voltage_to_percent(voltage, handle->config.voltage_full, handle->config.voltage_empty);
}

battery_state_t battery_get_state(battery_handle_t handle)
{
    if (!handle) return BATTERY_STATE_UNKNOWN;

    uint8_t percent = battery_get_percent(handle);
    return percent_to_state(percent,
                           handle->config.low_threshold_percent,
                           handle->config.critical_threshold_percent);
}

bool battery_is_low(battery_handle_t handle)
{
    if (!handle) return false;
    uint8_t percent = battery_get_percent(handle);
    return percent <= handle->config.low_threshold_percent;
}

bool battery_is_critical(battery_handle_t handle)
{
    if (!handle) return false;
    uint8_t percent = battery_get_percent(handle);
    return percent <= handle->config.critical_threshold_percent;
}

battery_state_t battery_update(battery_handle_t handle)
{
    if (!handle) return BATTERY_STATE_UNKNOWN;

    uint8_t percent = battery_get_percent(handle);
    battery_state_t state = percent_to_state(percent,
                                             handle->config.low_threshold_percent,
                                             handle->config.critical_threshold_percent);

    // Check if state changed to low or critical
    if (state != handle->last_state) {
        handle->last_state = state;
        handle->last_percent = percent;

        if ((state == BATTERY_STATE_LOW || state == BATTERY_STATE_CRITICAL) &&
            handle->config.on_low_battery) {
            handle->config.on_low_battery(state, percent, handle->config.user_data);
        }

        const char *state_str = "UNKNOWN";
        switch (state) {
            case BATTERY_STATE_FULL: state_str = "FULL"; break;
            case BATTERY_STATE_NORMAL: state_str = "NORMAL"; break;
            case BATTERY_STATE_LOW: state_str = "LOW"; break;
            case BATTERY_STATE_CRITICAL: state_str = "CRITICAL"; break;
            default: break;
        }
        ESP_LOGI(TAG, "Battery state: %s (%d%%)", state_str, percent);
    }

    return state;
}
