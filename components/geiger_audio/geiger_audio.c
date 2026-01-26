/**
 * @file geiger_audio.c
 * @brief Geiger counter sound effect generator implementation
 *
 * Uses LEDC PWM for tone generation and esp_timer for random click timing
 * Implements Poisson-distributed click intervals for realistic effect
 */

#include "geiger_audio.h"
#include <stdlib.h>
#include <math.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "GEIGER";

#define LEDC_TIMER      LEDC_TIMER_0
#define LEDC_MODE       LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL    LEDC_CHANNEL_0
#define LEDC_DUTY_RES   LEDC_TIMER_10_BIT
#define LEDC_DUTY_50    512     // 50% duty cycle

struct geiger_handle {
    geiger_config_t config;
    esp_timer_handle_t click_timer;
    esp_timer_handle_t off_timer;
    float clicks_per_sec;
    bool enabled;
    bool clicking;
};

// =============================================================================
// Static helpers
// =============================================================================

/**
 * @brief Generate exponentially distributed random interval
 *
 * For Poisson process, intervals between events follow exponential distribution
 * This creates realistic random clicking like a real Geiger counter
 */
static uint64_t random_interval_us(float rate)
{
    if (rate <= 0) return UINT64_MAX;

    // Generate uniform random [0, 1)
    uint32_t rand = esp_random();
    float u = (float)rand / (float)UINT32_MAX;

    // Avoid log(0)
    if (u < 0.0001f) u = 0.0001f;

    // Exponential distribution: -ln(u) / lambda
    float interval_sec = -logf(u) / rate;

    // Add some minimum interval to prevent buzzing
    if (interval_sec < 0.010f) interval_sec = 0.010f;

    return (uint64_t)(interval_sec * 1000000.0f);
}

static void start_click(geiger_handle_t handle)
{
    if (handle->clicking) return;

    handle->clicking = true;

    // Start PWM
    ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, LEDC_DUTY_50);
    ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);

    // Schedule click off
    esp_timer_start_once(handle->off_timer, handle->config.click_duration_us);
}

static void stop_click(geiger_handle_t handle)
{
    // Stop PWM
    ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, 0);
    ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);

    handle->clicking = false;
}

static void IRAM_ATTR click_timer_callback(void *arg)
{
    geiger_handle_t handle = (geiger_handle_t)arg;

    if (!handle->enabled || handle->clicks_per_sec <= 0) {
        return;
    }

    // Start click sound
    start_click(handle);

    // Schedule next click
    uint64_t next_interval = random_interval_us(handle->clicks_per_sec);
    esp_timer_start_once(handle->click_timer, next_interval);
}

static void IRAM_ATTR off_timer_callback(void *arg)
{
    geiger_handle_t handle = (geiger_handle_t)arg;
    stop_click(handle);
}

// =============================================================================
// Public API
// =============================================================================

esp_err_t geiger_init(const geiger_config_t *config, geiger_handle_t *handle)
{
    esp_err_t ret;

    struct geiger_handle *h = calloc(1, sizeof(struct geiger_handle));
    if (!h) return ESP_ERR_NO_MEM;

    h->config = *config;
    h->clicks_per_sec = 0;
    h->enabled = false;
    h->clicking = false;

    // Reset GPIO first
    gpio_reset_pin(config->gpio);

    // Configure LEDC timer
    ledc_timer_config_t timer_conf = {
        .speed_mode = LEDC_MODE,
        .timer_num = LEDC_TIMER,
        .duty_resolution = LEDC_DUTY_RES,
        .freq_hz = config->click_freq_hz,
        .clk_cfg = LEDC_AUTO_CLK
    };
    ret = ledc_timer_config(&timer_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LEDC timer config failed: %s", esp_err_to_name(ret));
        free(h);
        return ret;
    }

    // Configure LEDC channel
    ledc_channel_config_t channel_conf = {
        .speed_mode = LEDC_MODE,
        .channel = LEDC_CHANNEL,
        .timer_sel = LEDC_TIMER,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = config->gpio,
        .duty = 0,
        .hpoint = 0
    };
    ret = ledc_channel_config(&channel_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LEDC channel config failed: %s", esp_err_to_name(ret));
        free(h);
        return ret;
    }

    ESP_LOGI(TAG, "LEDC configured: GPIO%d, timer=%d, channel=%d",
             config->gpio, LEDC_TIMER, LEDC_CHANNEL);

    // Create click timer
    esp_timer_create_args_t click_timer_args = {
        .callback = click_timer_callback,
        .arg = h,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "geiger_click"
    };
    ret = esp_timer_create(&click_timer_args, &h->click_timer);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Click timer create failed");
        free(h);
        return ret;
    }

    // Create off timer
    esp_timer_create_args_t off_timer_args = {
        .callback = off_timer_callback,
        .arg = h,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "geiger_off"
    };
    ret = esp_timer_create(&off_timer_args, &h->off_timer);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Off timer create failed");
        esp_timer_delete(h->click_timer);
        free(h);
        return ret;
    }

    ESP_LOGI(TAG, "Geiger audio initialized on GPIO%d, freq=%luHz",
             config->gpio, (unsigned long)config->click_freq_hz);

    *handle = h;
    return ESP_OK;
}

esp_err_t geiger_deinit(geiger_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    geiger_enable(handle, false);

    esp_timer_stop(handle->click_timer);
    esp_timer_stop(handle->off_timer);
    esp_timer_delete(handle->click_timer);
    esp_timer_delete(handle->off_timer);

    ledc_stop(LEDC_MODE, LEDC_CHANNEL, 0);

    free(handle);
    return ESP_OK;
}

esp_err_t geiger_enable(geiger_handle_t handle, bool enable)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    if (enable && !handle->enabled) {
        handle->enabled = true;
        if (handle->clicks_per_sec > 0) {
            uint64_t interval = random_interval_us(handle->clicks_per_sec);
            esp_timer_start_once(handle->click_timer, interval);
        }
        ESP_LOGI(TAG, "Audio enabled");
    } else if (!enable && handle->enabled) {
        handle->enabled = false;
        esp_timer_stop(handle->click_timer);
        esp_timer_stop(handle->off_timer);
        stop_click(handle);
        ESP_LOGI(TAG, "Audio disabled");
    }

    return ESP_OK;
}

bool geiger_is_enabled(geiger_handle_t handle)
{
    return handle ? handle->enabled : false;
}

esp_err_t geiger_set_rate(geiger_handle_t handle, float clicks_per_sec)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    float old_rate = handle->clicks_per_sec;
    handle->clicks_per_sec = clicks_per_sec;

    // If rate changed from zero to non-zero while enabled, start clicking
    if (handle->enabled && old_rate <= 0 && clicks_per_sec > 0) {
        uint64_t interval = random_interval_us(clicks_per_sec);
        esp_timer_start_once(handle->click_timer, interval);
    }
    // If rate changed to zero, stop
    else if (clicks_per_sec <= 0) {
        esp_timer_stop(handle->click_timer);
    }

    return ESP_OK;
}

float geiger_get_rate(geiger_handle_t handle)
{
    return handle ? handle->clicks_per_sec : 0;
}

esp_err_t geiger_click(geiger_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    start_click(handle);
    return ESP_OK;
}

esp_err_t geiger_set_frequency(geiger_handle_t handle, uint32_t freq_hz)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->config.click_freq_hz = freq_hz;
    return ledc_set_freq(LEDC_MODE, LEDC_TIMER, freq_hz);
}

esp_err_t geiger_set_duration(geiger_handle_t handle, uint32_t duration_us)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->config.click_duration_us = duration_us;
    return ESP_OK;
}

esp_err_t geiger_test_tone(geiger_handle_t handle, uint32_t duration_ms)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    ESP_LOGI(TAG, "Test tone: %lu ms", (unsigned long)duration_ms);

    ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, LEDC_DUTY_50);
    ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);

    vTaskDelay(pdMS_TO_TICKS(duration_ms));

    ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, 0);
    ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);

    return ESP_OK;
}
