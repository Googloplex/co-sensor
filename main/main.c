/**
 * @file main.c
 * @brief CO-Sensor main application
 *
 * Portable carbon monoxide detector with cyberpunk aesthetics.
 * Features: MQ-7 sensor, SSD1309 OLED, WS2812 LED, Geiger-style audio
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include "app_config.h"
#include "ssd1309.h"
#include "mq7.h"
#include "geiger_audio.h"
#include "led_effects.h"
#include "alert_system.h"
#include "cyber_ui.h"

// =============================================================================
// Logging tags
// =============================================================================

static const char *TAG = TAG_MAIN;

// =============================================================================
// Global handles
// =============================================================================

static ssd1309_handle_t g_display = NULL;
static mq7_handle_t g_sensor = NULL;
static geiger_handle_t g_geiger = NULL;
static led_effects_handle_t g_led = NULL;
static alert_handle_t g_alert = NULL;
static cyber_ui_handle_t g_ui = NULL;

// =============================================================================
// Shared state (protected by mutex)
// =============================================================================

static SemaphoreHandle_t g_state_mutex = NULL;

typedef struct {
    float current_ppm;
    alert_level_t alert_level;
    bool is_warming_up;
    int warmup_seconds_left;
    uint8_t battery_percent;
} app_state_t;

static app_state_t g_state = {
    .current_ppm = 0.0f,
    .alert_level = ALERT_SAFE,
    .is_warming_up = true,
    .warmup_seconds_left = APP_WARMUP_TIME_SEC,
    .battery_percent = 100,
};

// =============================================================================
// State access helpers
// =============================================================================

static void state_lock(void) {
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
}

static void state_unlock(void) {
    xSemaphoreGive(g_state_mutex);
}

// =============================================================================
// Alert level callbacks
// =============================================================================

static void on_alert_level_changed(alert_level_t old_level, alert_level_t new_level, void *user_data) {
    ESP_LOGI(TAG, "Alert level changed: %d -> %d", old_level, new_level);

    // Update LED effect based on level
    switch (new_level) {
        case ALERT_SAFE:
            led_effects_set_mode(g_led, LED_MODE_BREATHE);
            led_effects_set_color(g_led, 0, 255, 0);  // Green
            led_effects_set_speed(g_led, 2000);
            geiger_set_rate(g_geiger, GEIGER_RATE_SAFE);
            break;

        case ALERT_LOW:
            led_effects_set_mode(g_led, LED_MODE_BREATHE);
            led_effects_set_color(g_led, 255, 255, 0);  // Yellow
            led_effects_set_speed(g_led, 1500);
            geiger_set_rate(g_geiger, GEIGER_RATE_LOW);
            break;

        case ALERT_MEDIUM:
            led_effects_set_mode(g_led, LED_MODE_PULSE);
            led_effects_set_color(g_led, 255, 165, 0);  // Orange
            led_effects_set_speed(g_led, 1000);
            geiger_set_rate(g_geiger, GEIGER_RATE_MEDIUM);
            break;

        case ALERT_HIGH:
            led_effects_set_mode(g_led, LED_MODE_STROBE);
            led_effects_set_color(g_led, 255, 0, 0);  // Red
            led_effects_set_speed(g_led, 500);
            geiger_set_rate(g_geiger, GEIGER_RATE_HIGH);
            break;

        case ALERT_CRITICAL:
            led_effects_set_mode(g_led, LED_MODE_STROBE);
            led_effects_set_color(g_led, 255, 0, 0);  // Red fast
            led_effects_set_speed(g_led, 200);
            geiger_set_rate(g_geiger, GEIGER_RATE_CRITICAL);
            // Trigger UI glitch
            cyber_ui_trigger_glitch(g_ui, 200, 500);
            break;
    }
}

// =============================================================================
// Sensor Task
// =============================================================================

static void sensor_task(void *arg) {
    ESP_LOGI(TAG_SENSOR, "Sensor task started");

    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        state_lock();
        bool warming_up = g_state.is_warming_up;
        state_unlock();

        if (!warming_up) {
#if APP_SIMULATE_SENSOR
            // Simulation mode: generate fake readings
            static float sim_ppm = 0;
            static int sim_direction = 1;

            sim_ppm += sim_direction * (float)(esp_random() % 10) / 5.0f;
            if (sim_ppm > 500) sim_direction = -1;
            if (sim_ppm < 0) {
                sim_ppm = 0;
                sim_direction = 1;
            }

            float ppm = sim_ppm;
#else
            float ppm = mq7_read_ppm(g_sensor);
#endif

            // Update state
            state_lock();
            g_state.current_ppm = ppm;
            g_state.alert_level = alert_get_level(g_alert, ppm);
            state_unlock();

            // Update alert system (triggers callbacks on level change)
            alert_update(g_alert, ppm);

            ESP_LOGD(TAG_SENSOR, "PPM: %.1f", ppm);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_SENSOR_PERIOD_MS));
    }
}

// =============================================================================
// Display Task
// =============================================================================

static void display_task(void *arg) {
    ESP_LOGI(TAG_DISPLAY, "Display task started");

    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        // Update animation frame
        cyber_ui_update(g_ui);

        // Get current state
        state_lock();
        float ppm = g_state.current_ppm;
        alert_level_t level = g_state.alert_level;
        bool warming_up = g_state.is_warming_up;
        int warmup_left = g_state.warmup_seconds_left;
        uint8_t battery = g_state.battery_percent;
        state_unlock();

        // Update battery indicator
        cyber_ui_set_battery(g_ui, battery);

        // Render appropriate screen
        if (warming_up) {
            int progress = 100 - (warmup_left * 100 / APP_WARMUP_TIME_SEC);
            cyber_ui_show_warmup(g_ui, warmup_left, progress);
        } else if (level >= ALERT_HIGH) {
            cyber_ui_show_alert(g_ui, ppm, level);
        } else {
            cyber_ui_show_main(g_ui, ppm, level);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_DISPLAY_PERIOD_MS));
    }
}

// =============================================================================
// LED Task
// =============================================================================

static void led_task(void *arg) {
    ESP_LOGI(TAG_LED, "LED task started");

    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        led_effects_update(g_led);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_LED_PERIOD_MS));
    }
}

// =============================================================================
// Warmup Task
// =============================================================================

static void warmup_task(void *arg) {
    ESP_LOGI(TAG, "Starting sensor warmup (%d seconds)", APP_WARMUP_TIME_SEC);

    // Show boot screen first
    cyber_ui_show_boot(g_ui);
    vTaskDelay(pdMS_TO_TICKS(2000));

    // Set LED to warmup indicator
    led_effects_set_mode(g_led, LED_MODE_BREATHE);
    led_effects_set_color(g_led, 0, 0, 255);  // Blue
    led_effects_set_speed(g_led, 3000);

    // Countdown
    for (int i = APP_WARMUP_TIME_SEC; i > 0; i--) {
        state_lock();
        g_state.warmup_seconds_left = i;
        state_unlock();

        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // Warmup complete
    state_lock();
    g_state.is_warming_up = false;
    g_state.warmup_seconds_left = 0;
    state_unlock();

    ESP_LOGI(TAG, "Warmup complete, sensor ready");

    // Trigger transition glitch effect
    cyber_ui_trigger_glitch(g_ui, 100, 300);

    // Enable geiger audio
    geiger_enable(g_geiger, true);

    // Set LED to safe mode
    led_effects_set_color(g_led, 0, 255, 0);  // Green

    // This task is done
    vTaskDelete(NULL);
}

// =============================================================================
// Hardware initialization
// =============================================================================

static esp_err_t init_display(void) {
    ESP_LOGI(TAG, "Initializing display...");

    ssd1309_config_t config = {
        .i2c_port = APP_I2C_PORT,
        .i2c_addr = DISPLAY_I2C_ADDR,
        .sda_gpio = APP_I2C_SDA_GPIO,
        .scl_gpio = APP_I2C_SCL_GPIO,
        .i2c_freq_hz = APP_I2C_FREQ_HZ,
        .width = DISPLAY_WIDTH,
        .height = DISPLAY_HEIGHT,
    };

    esp_err_t ret = ssd1309_init(&config, &g_display);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Display init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ssd1309_clear(g_display);
    ssd1309_update(g_display);

    return ESP_OK;
}

static esp_err_t init_sensor(void) {
    ESP_LOGI(TAG, "Initializing MQ-7 sensor...");

    mq7_config_t config = {
        .adc_gpio = APP_MQ7_GPIO,
        .adc_unit = APP_MQ7_ADC_UNIT,
        .adc_atten = APP_MQ7_ADC_ATTEN,
    };

    esp_err_t ret = mq7_init(&config, &g_sensor);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Sensor init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    return ESP_OK;
}

static esp_err_t init_geiger(void) {
    ESP_LOGI(TAG, "Initializing geiger audio...");

    geiger_config_t config = {
        .gpio = APP_BUZZER_GPIO,
        .click_freq_hz = GEIGER_CLICK_FREQ_HZ,
        .click_duration_us = GEIGER_CLICK_DURATION_US,
    };

    esp_err_t ret = geiger_init(&config, &g_geiger);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Geiger init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    return ESP_OK;
}

static esp_err_t init_led(void) {
    ESP_LOGI(TAG, "Initializing LED effects...");

    led_effects_config_t config = {
        .gpio = APP_LED_GPIO,
        .led_count = APP_LED_COUNT,
    };

    esp_err_t ret = led_effects_init(&config, &g_led);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LED init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    return ESP_OK;
}

static esp_err_t init_alert(void) {
    ESP_LOGI(TAG, "Initializing alert system...");

    alert_config_t config = {
        .threshold_low = ALERT_THRESHOLD_LOW,
        .threshold_medium = ALERT_THRESHOLD_MEDIUM,
        .threshold_high = ALERT_THRESHOLD_HIGH,
        .threshold_critical = ALERT_THRESHOLD_CRITICAL,
        .hysteresis_ppm = 5.0f,
        .on_level_changed = on_alert_level_changed,
        .user_data = NULL,
    };

    esp_err_t ret = alert_init(&config, &g_alert);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Alert init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    return ESP_OK;
}

static esp_err_t init_ui(void) {
    ESP_LOGI(TAG, "Initializing cyber UI...");

    cyber_ui_config_t config = {
        .display = g_display,
        .enable_glitch = true,
        .enable_scanlines = true,
        .contrast = 0xFF,
    };

    esp_err_t ret = cyber_ui_init(&config, &g_ui);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UI init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    return ESP_OK;
}

// =============================================================================
// Main entry point
// =============================================================================

void app_main(void) {
    ESP_LOGI(TAG, "CO-Sensor starting...");
    ESP_LOGI(TAG, "Free heap: %lu bytes", esp_get_free_heap_size());

    // Initialize NVS (required for WiFi, but also useful for calibration storage)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Create state mutex
    g_state_mutex = xSemaphoreCreateMutex();
    configASSERT(g_state_mutex);

    // Initialize hardware in order
    ESP_ERROR_CHECK(init_display());
    ESP_ERROR_CHECK(init_ui());
    ESP_ERROR_CHECK(init_sensor());
    ESP_ERROR_CHECK(init_geiger());
    ESP_ERROR_CHECK(init_led());
    ESP_ERROR_CHECK(init_alert());

    ESP_LOGI(TAG, "Hardware initialized");

    // Create tasks
    // Sensor task - high priority, runs on core 0
    xTaskCreatePinnedToCore(sensor_task, "sensor", 4096, NULL, 5, NULL, 0);

    // Display task - medium priority, runs on core 0
    xTaskCreatePinnedToCore(display_task, "display", 8192, NULL, 4, NULL, 0);

    // LED task - lower priority
    xTaskCreatePinnedToCore(led_task, "led", 2048, NULL, 3, NULL, 0);

    // Warmup task - one-shot, medium priority
    xTaskCreate(warmup_task, "warmup", 2048, NULL, 4, NULL);

    ESP_LOGI(TAG, "Tasks started");
    ESP_LOGI(TAG, "Free heap after init: %lu bytes", esp_get_free_heap_size());
}
