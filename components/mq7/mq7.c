/**
 * @file mq7.c
 * @brief MQ-7 Carbon Monoxide sensor driver implementation
 */

#include "mq7.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

static const char *TAG = "MQ7";

// NVS namespace and key
#define NVS_NAMESPACE   "mq7"
#define NVS_KEY_R0      "r0"

// MQ-7 sensor characteristics
#define MQ7_R0_CLEAN_AIR_FACTOR     27.0f   // Rs/R0 in clean air
#define MQ7_R0_DEFAULT              10.0f   // Default R0 in kOhm
#define ADC_MAX_VALUE               4095    // 12-bit ADC
#define ADC_VREF_MV                 3300    // Reference voltage

// Moving average filter
#define FILTER_SAMPLES              10

// Handle structure
struct mq7_handle {
    mq7_config_t config;
    adc_oneshot_unit_handle_t adc_handle;
    adc_cali_handle_t cali_handle;
    adc_channel_t adc_channel;
    mq7_state_t state;
    int64_t warmup_start_us;
    float r0;                       // Calibrated R0 in kOhm
    float last_ppm;
    int filter_buf[FILTER_SAMPLES];
    int filter_idx;
    bool filter_filled;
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

static float calculate_rs(int voltage_mv, float r_load_kohm)
{
    // Rs = (Vc * RL) / Vout - RL
    // Where Vc = 3.3V (supply), RL = load resistor, Vout = sensor output
    if (voltage_mv <= 0) return 0;
    float vout = (float)voltage_mv / 1000.0f;
    float rs = (3.3f * r_load_kohm / vout) - r_load_kohm;
    return rs > 0 ? rs : 0;
}

static float ratio_to_ppm(float ratio)
{
    // MQ-7 sensitivity curve approximation
    // log(ppm) = (log(ratio) - b) / m
    // Based on datasheet curve: CO detection 10-1000 ppm
    // Approximate: ppm = 98.322 * pow(ratio, -1.458)

    // Very low ratio = very high CO (sensor saturated)
    if (ratio <= 0.01f) return 9999.0f;

    // Curve fitting for MQ-7
    // Using power regression on datasheet curve points
    float ppm = 98.322f * powf(ratio, -1.458f);

    if (ppm < 0) ppm = 0;

    return ppm;
}

static int filter_add(struct mq7_handle *handle, int value)
{
    handle->filter_buf[handle->filter_idx] = value;
    handle->filter_idx = (handle->filter_idx + 1) % FILTER_SAMPLES;
    if (handle->filter_idx == 0) {
        handle->filter_filled = true;
    }

    int sum = 0;
    int count = handle->filter_filled ? FILTER_SAMPLES : handle->filter_idx;
    for (int i = 0; i < count; i++) {
        sum += handle->filter_buf[i];
    }
    return sum / count;
}

static float simulate_ppm(void)
{
    // Simulate varying CO levels for testing
    static float sim_ppm = 5.0f;
    static int direction = 1;

    sim_ppm += direction * 0.5f;
    if (sim_ppm > 100) direction = -1;
    if (sim_ppm < 5) direction = 1;

    // Add some noise
    sim_ppm += ((float)(esp_random() % 100) / 100.0f) - 0.5f;

    return sim_ppm;
}

// =============================================================================
// Public API
// =============================================================================

esp_err_t mq7_init(const mq7_config_t *config, mq7_handle_t *handle)
{
    esp_err_t ret;

    struct mq7_handle *h = calloc(1, sizeof(struct mq7_handle));
    if (!h) {
        return ESP_ERR_NO_MEM;
    }

    memcpy(&h->config, config, sizeof(mq7_config_t));
    h->state = MQ7_STATE_IDLE;
    h->r0 = MQ7_R0_DEFAULT;

    if (!config->simulate) {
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
    }

    // Load saved calibration
    mq7_load_calibration(h);

    // Start warmup timer
    h->warmup_start_us = esp_timer_get_time();
    h->state = MQ7_STATE_WARMING_UP;

    ESP_LOGI(TAG, "MQ-7 initialized on GPIO%d, R0=%.2f kOhm, warmup=%lus",
             (int)config->adc_gpio, h->r0, (unsigned long)config->warmup_time_sec);

    *handle = h;
    return ESP_OK;
}

esp_err_t mq7_deinit(mq7_handle_t handle)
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

mq7_state_t mq7_get_state(mq7_handle_t handle)
{
    if (!handle) return MQ7_STATE_ERROR;

    // Check if warmup is complete
    if (handle->state == MQ7_STATE_WARMING_UP) {
        int64_t elapsed_us = esp_timer_get_time() - handle->warmup_start_us;
        int64_t warmup_us = (int64_t)handle->config.warmup_time_sec * 1000000;
        if (elapsed_us >= warmup_us) {
            handle->state = MQ7_STATE_READY;
            ESP_LOGI(TAG, "Sensor warmup complete");
        }
    }

    return handle->state;
}

bool mq7_is_warming_up(mq7_handle_t handle)
{
    return mq7_get_state(handle) == MQ7_STATE_WARMING_UP;
}

uint8_t mq7_get_warmup_progress(mq7_handle_t handle)
{
    if (!handle) return 0;
    if (handle->state != MQ7_STATE_WARMING_UP) return 100;

    int64_t elapsed_us = esp_timer_get_time() - handle->warmup_start_us;
    int64_t warmup_us = (int64_t)handle->config.warmup_time_sec * 1000000;

    uint8_t progress = (uint8_t)((elapsed_us * 100) / warmup_us);
    return progress > 100 ? 100 : progress;
}

uint32_t mq7_get_warmup_remaining(mq7_handle_t handle)
{
    if (!handle) return 0;
    if (handle->state != MQ7_STATE_WARMING_UP) return 0;

    int64_t elapsed_us = esp_timer_get_time() - handle->warmup_start_us;
    int64_t warmup_us = (int64_t)handle->config.warmup_time_sec * 1000000;
    int64_t remaining_us = warmup_us - elapsed_us;

    return remaining_us > 0 ? (uint32_t)(remaining_us / 1000000) : 0;
}

esp_err_t mq7_read_raw(mq7_handle_t handle, int *raw)
{
    if (!handle || !raw) return ESP_ERR_INVALID_ARG;

    if (handle->config.simulate) {
        *raw = 2048 + (esp_random() % 1000) - 500;
        return ESP_OK;
    }

    return adc_oneshot_read(handle->adc_handle, handle->adc_channel, raw);
}

esp_err_t mq7_read_voltage_mv(mq7_handle_t handle, int *voltage_mv)
{
    if (!handle || !voltage_mv) return ESP_ERR_INVALID_ARG;

    int raw;
    esp_err_t ret = mq7_read_raw(handle, &raw);
    if (ret != ESP_OK) return ret;

    // Apply filter
    raw = filter_add(handle, raw);

    if (handle->cali_handle) {
        return adc_cali_raw_to_voltage(handle->cali_handle, raw, voltage_mv);
    }

    // Manual conversion if no calibration
    *voltage_mv = (raw * ADC_VREF_MV) / ADC_MAX_VALUE;
    return ESP_OK;
}

float mq7_read_ppm(mq7_handle_t handle)
{
    if (!handle) return 0.0f;

    if (handle->config.simulate) {
        float ppm = simulate_ppm();
        handle->last_ppm = ppm;
        return ppm;
    }

    // Check sensor state
    mq7_get_state(handle);
    if (handle->state != MQ7_STATE_READY) {
        return 0.0f;
    }

    // Read raw ADC first for debug
    int raw = 0;
    esp_err_t ret = mq7_read_raw(handle, &raw);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ADC read failed: %s", esp_err_to_name(ret));
        return 0.0f;
    }

    int voltage_mv;
    ret = mq7_read_voltage_mv(handle, &voltage_mv);
    if (ret != ESP_OK) return 0.0f;

    // Calculate Rs
    float rs = calculate_rs(voltage_mv, handle->config.r_load_kohm);

    // Calculate ratio
    float ratio = rs / handle->r0;

    // Convert to ppm
    float ppm = ratio_to_ppm(ratio);
    handle->last_ppm = ppm;

    // Debug output
    static int dbg_cnt = 0;
    if (++dbg_cnt >= 10) {  // Every 1 second
        ESP_LOGI(TAG, "RAW=%d V=%dmV Rs=%.1fk R0=%.1fk ratio=%.2f ppm=%.1f",
                 raw, voltage_mv, rs, handle->r0, ratio, ppm);
        dbg_cnt = 0;
    }

    return ppm;
}

esp_err_t mq7_calibrate(mq7_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    ESP_LOGI(TAG, "Starting calibration in clean air...");

    // Average multiple readings
    float rs_sum = 0;
    int samples = 50;

    for (int i = 0; i < samples; i++) {
        int voltage_mv;
        esp_err_t ret = mq7_read_voltage_mv(handle, &voltage_mv);
        if (ret != ESP_OK) return ret;

        rs_sum += calculate_rs(voltage_mv, handle->config.r_load_kohm);
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    float rs_avg = rs_sum / samples;

    // In clean air, Rs/R0 = MQ7_R0_CLEAN_AIR_FACTOR
    // So R0 = Rs / MQ7_R0_CLEAN_AIR_FACTOR
    handle->r0 = rs_avg / MQ7_R0_CLEAN_AIR_FACTOR;

    if (handle->r0 < 0.1f) handle->r0 = 0.1f;  // Sanity check
    if (handle->r0 > 100.0f) handle->r0 = 100.0f;

    ESP_LOGI(TAG, "Calibration complete: R0 = %.2f kOhm", handle->r0);

    // Save to NVS
    nvs_handle_t nvs;
    esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (ret == ESP_OK) {
        uint32_t r0_int = *(uint32_t *)&handle->r0;  // Float to int bits
        nvs_set_u32(nvs, NVS_KEY_R0, r0_int);
        nvs_commit(nvs);
        nvs_close(nvs);
        ESP_LOGI(TAG, "Calibration saved to NVS");
    }

    return ESP_OK;
}

esp_err_t mq7_load_calibration(mq7_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    nvs_handle_t nvs;
    esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (ret == ESP_OK) {
        uint32_t r0_int;
        ret = nvs_get_u32(nvs, NVS_KEY_R0, &r0_int);
        if (ret == ESP_OK) {
            handle->r0 = *(float *)&r0_int;  // Int bits to float
            ESP_LOGI(TAG, "Loaded calibration from NVS: R0 = %.2f kOhm", handle->r0);
        }
        nvs_close(nvs);
    }

    return ret;
}

float mq7_get_r0(mq7_handle_t handle)
{
    return handle ? handle->r0 : 0;
}

float mq7_get_ratio(mq7_handle_t handle)
{
    if (!handle) return 0;

    int voltage_mv;
    if (mq7_read_voltage_mv(handle, &voltage_mv) != ESP_OK) return 0;

    float rs = calculate_rs(voltage_mv, handle->config.r_load_kohm);
    return handle->r0 > 0 ? rs / handle->r0 : 0;
}
