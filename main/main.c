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
#include "battery.h"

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
static battery_handle_t g_battery = NULL;

// =============================================================================
// Shared state (protected by mutex)
// =============================================================================

static SemaphoreHandle_t g_state_mutex = NULL;

typedef struct {
    float current_ppm;
    alert_level_t alert_level;
    bool is_booting;        // Boot screen phase
    bool is_warming_up;
    int warmup_seconds_left;
    uint8_t battery_percent;
    battery_state_t battery_state;
    bool battery_warning_shown;
} app_state_t;

static app_state_t g_state = {
    .current_ppm = 0.0f,
    .alert_level = ALERT_SAFE,
    .is_booting = true,
    .is_warming_up = true,
    .warmup_seconds_left = APP_WARMUP_TIME_SEC,
    .battery_percent = 100,
    .battery_state = BATTERY_STATE_UNKNOWN,
    .battery_warning_shown = false,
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
// Dynamic Geiger Rate Calculation
// =============================================================================

#if GEIGER_DYNAMIC_RATE
/**
 * @brief Calculate geiger click rate based on current PPM
 *
 * Smoothly interpolates between rate levels based on ppm value
 * instead of jumping only on level changes
 */
static float calculate_dynamic_geiger_rate(float ppm)
{
    if (ppm <= 0) {
        return GEIGER_RATE_SAFE;
    }

    // Define thresholds and rates
    const float thresholds[] = { 0, ALERT_THRESHOLD_LOW, ALERT_THRESHOLD_MEDIUM,
                                  ALERT_THRESHOLD_HIGH, ALERT_THRESHOLD_CRITICAL };
    const float rates[] = { GEIGER_RATE_SAFE, GEIGER_RATE_LOW, GEIGER_RATE_MEDIUM,
                            GEIGER_RATE_HIGH, GEIGER_RATE_CRITICAL };
    const int num_levels = 5;

    // Find which range we're in and interpolate
    for (int i = 0; i < num_levels - 1; i++) {
        if (ppm >= thresholds[i] && ppm < thresholds[i + 1]) {
            float range = thresholds[i + 1] - thresholds[i];
            float pos = (ppm - thresholds[i]) / range;
            return rates[i] + pos * (rates[i + 1] - rates[i]);
        }
    }

    // Above critical threshold
    return GEIGER_RATE_CRITICAL;
}
#endif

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
#if !GEIGER_DYNAMIC_RATE
            geiger_set_rate(g_geiger, GEIGER_RATE_SAFE);
#endif
            break;

        case ALERT_LOW:
            led_effects_set_mode(g_led, LED_MODE_BREATHE);
            led_effects_set_color(g_led, 255, 255, 0);  // Yellow
            led_effects_set_speed(g_led, 1500);
#if !GEIGER_DYNAMIC_RATE
            geiger_set_rate(g_geiger, GEIGER_RATE_LOW);
#endif
            break;

        case ALERT_MEDIUM:
            led_effects_set_mode(g_led, LED_MODE_PULSE);
            led_effects_set_color(g_led, 255, 165, 0);  // Orange
            led_effects_set_speed(g_led, 1000);
#if !GEIGER_DYNAMIC_RATE
            geiger_set_rate(g_geiger, GEIGER_RATE_MEDIUM);
#endif
            break;

        case ALERT_HIGH:
            led_effects_set_mode(g_led, LED_MODE_STROBE);
            led_effects_set_color(g_led, 255, 0, 0);  // Red
            led_effects_set_speed(g_led, 500);
#if !GEIGER_DYNAMIC_RATE
            geiger_set_rate(g_geiger, GEIGER_RATE_HIGH);
#endif
            break;

        case ALERT_CRITICAL:
            led_effects_set_mode(g_led, LED_MODE_STROBE);
            led_effects_set_color(g_led, 255, 0, 0);  // Red fast
            led_effects_set_speed(g_led, 200);
#if !GEIGER_DYNAMIC_RATE
            geiger_set_rate(g_geiger, GEIGER_RATE_CRITICAL);
#endif
            // Trigger UI glitch
            if (g_ui) {
                cyber_ui_trigger_glitch(g_ui, 200, 500);
            }
            break;

        case ALERT_WARMUP:
            led_effects_set_mode(g_led, LED_MODE_BREATHE);
            led_effects_set_color(g_led, 0, 100, 255);  // Blue
            led_effects_set_speed(g_led, 2000);
            geiger_set_rate(g_geiger, 0);  // Always silent during warmup
            break;

        case ALERT_LEVEL_COUNT:
            // Not a real level, just enum count
            break;
    }
}

// =============================================================================
// Battery callbacks
// =============================================================================

static void on_battery_low(battery_state_t state, uint8_t percent, void *user_data) {
    const char *state_str = (state == BATTERY_STATE_CRITICAL) ? "CRITICAL" : "LOW";
    ESP_LOGW(TAG, "Battery %s: %d%%", state_str, percent);

    // Skip effects during boot/warmup to avoid race conditions
    if (g_state.is_booting || g_state.is_warming_up) {
        return;
    }

    // Flash LED orange/red to indicate low battery
    if (state == BATTERY_STATE_CRITICAL) {
        // Brief red strobe for critical
        led_effects_set_mode(g_led, LED_MODE_STROBE);
        led_effects_set_color(g_led, 255, 0, 0);
        led_effects_set_speed(g_led, 100);
    } else {
        // Orange pulse for low
        led_effects_set_mode(g_led, LED_MODE_PULSE);
        led_effects_set_color(g_led, 255, 100, 0);
        led_effects_set_speed(g_led, 500);
    }

    // Trigger UI glitch to draw attention
    if (g_ui) {
        cyber_ui_trigger_glitch(g_ui, 150, 200);
    }

    // Play warning click
    geiger_click(g_geiger);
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

#if GEIGER_DYNAMIC_RATE
            // Update geiger rate dynamically based on ppm (not just level changes)
            float dynamic_rate = calculate_dynamic_geiger_rate(ppm);
            geiger_set_rate(g_geiger, dynamic_rate);
#endif

            // Log every second (10 readings at 100ms interval)
            static int log_counter = 0;
            if (++log_counter >= 10) {
                ESP_LOGI(TAG_SENSOR, "CO: %.1f ppm (level: %d)", ppm, g_state.alert_level);
                log_counter = 0;
            }
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_SENSOR_PERIOD_MS));
    }
}

// =============================================================================
// Display Task
// =============================================================================

static void display_task(void *arg) {
    ESP_LOGI(TAG_DISPLAY, "Display task started");

    if (g_ui == NULL) {
        ESP_LOGW(TAG_DISPLAY, "No UI - display task exiting");
        vTaskDelete(NULL);
        return;
    }

    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        // Update animation frame
        cyber_ui_update(g_ui);

        // Get current state
        state_lock();
        float ppm = g_state.current_ppm;
        alert_level_t level = g_state.alert_level;
        bool booting = g_state.is_booting;
        bool warming_up = g_state.is_warming_up;
        int warmup_left = g_state.warmup_seconds_left;
        uint8_t battery = g_state.battery_percent;
        state_unlock();

        // Update battery indicator
        cyber_ui_set_battery(g_ui, battery);

        // Render appropriate screen
        if (booting) {
            cyber_ui_show_boot(g_ui);
        } else if (warming_up) {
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
// Battery Task
// =============================================================================

static void battery_task(void *arg) {
    ESP_LOGI(TAG, "Battery task started");

    // Wait for boot phase to complete before checking battery
    while (g_state.is_booting) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        // Update battery and check thresholds
        battery_state_t state = battery_update(g_battery);
        uint8_t percent = battery_get_percent(g_battery);

        // Update state
        state_lock();
        g_state.battery_percent = percent;
        g_state.battery_state = state;
        state_unlock();

        ESP_LOGD(TAG, "Battery: %d%% (%.2fV)", percent, battery_read_voltage(g_battery));

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_BATTERY_PERIOD_MS));
    }
}

// =============================================================================
// Warmup Task
// =============================================================================

static void warmup_task(void *arg) {
    ESP_LOGI(TAG, "Starting sensor warmup (%d seconds)", APP_WARMUP_TIME_SEC);

    // Boot screen phase (6 seconds)
    ESP_LOGI(TAG, "Showing boot screen...");

    // Startup glitch effect
    if (g_ui) {
        cyber_ui_trigger_glitch(g_ui, 150, 1000);
    }

    vTaskDelay(pdMS_TO_TICKS(6000));

    // End boot phase, start warmup display
    state_lock();
    g_state.is_booting = false;
    state_unlock();
    ESP_LOGI(TAG, "Boot complete, starting warmup countdown");

    // Test beeps before warmup starts
    for (int i = 0; i < 3; i++) {
        geiger_click(g_geiger);
        vTaskDelay(pdMS_TO_TICKS(150));
    }

    // Set LED to warmup indicator - start with red breathing
    led_effects_set_mode(g_led, LED_MODE_BREATHE);
    led_effects_set_color(g_led, 255, 0, 0);  // Start red
    led_effects_set_speed(g_led, 2000);

    // Countdown with color gradient: red → orange → yellow → green
    for (int i = APP_WARMUP_TIME_SEC; i > 0; i--) {
        state_lock();
        g_state.warmup_seconds_left = i;
        state_unlock();

        // Calculate progress (0.0 = start, 1.0 = end)
        float progress = 1.0f - ((float)i / (float)APP_WARMUP_TIME_SEC);

        // Interpolate color: red(255,0,0) → yellow(255,255,0) → green(0,255,0)
        uint8_t r, g_color;
        if (progress < 0.5f) {
            // Red to Yellow (0% - 50%)
            r = 255;
            g_color = (uint8_t)(255 * (progress * 2.0f));
        } else {
            // Yellow to Green (50% - 100%)
            r = (uint8_t)(255 * (1.0f - (progress - 0.5f) * 2.0f));
            g_color = 255;
        }

        led_effects_set_color(g_led, r, g_color, 0);

        // Speed up breathing slightly as we get closer to ready
        uint32_t speed = 2000 - (uint32_t)(progress * 1000);  // 2000ms → 1000ms
        led_effects_set_speed(g_led, speed);

        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // Warmup complete
    state_lock();
    g_state.is_warming_up = false;
    g_state.warmup_seconds_left = 0;
    state_unlock();

    ESP_LOGI(TAG, "Warmup complete, sensor ready");

    // Trigger transition glitch effect
    if (g_ui) {
        cyber_ui_trigger_glitch(g_ui, 100, 1000);
    }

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
    ESP_LOGI(TAG, "Initializing display (I2C SDA=%d, SCL=%d)...",
             APP_I2C_SDA_GPIO, APP_I2C_SCL_GPIO);

    // Try both common SSD1309 addresses
    const uint8_t addresses[] = { 0x3C, 0x3D };
    esp_err_t ret = ESP_FAIL;

    ssd1309_config_t config = {
        .i2c_port = APP_I2C_PORT,
        .sda_gpio = APP_I2C_SDA_GPIO,
        .scl_gpio = APP_I2C_SCL_GPIO,
        .i2c_freq_hz = APP_I2C_FREQ_HZ,
        .width = DISPLAY_WIDTH,
        .height = DISPLAY_HEIGHT,
    };

    for (int i = 0; i < 2; i++) {
        config.i2c_addr = addresses[i];
        ESP_LOGI(TAG, "Trying display at 0x%02X...", addresses[i]);

        ret = ssd1309_init(&config, &g_display);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Display found at 0x%02X", addresses[i]);
            break;
        }
        ESP_LOGW(TAG, "No display at 0x%02X", addresses[i]);
    }

    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Display not found - continuing without display");
        ESP_LOGW(TAG, "Check: 1) Display connected? 2) SDA/SCL pins correct? 3) Pull-up resistors?");
        g_display = NULL;
        return ESP_OK;  // Don't fail, continue without display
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
        .warmup_time_sec = APP_WARMUP_TIME_SEC,
        .r_load_kohm = 10.0f,   // 10k load resistor
        .simulate = false,
    };

    esp_err_t ret = mq7_init(&config, &g_sensor);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Sensor init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    return ESP_OK;
}

static esp_err_t init_geiger(void) {
    ESP_LOGI(TAG, "Initializing geiger audio on GPIO%d...", APP_BUZZER_GPIO);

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

    // Long test tone at startup (500ms) to verify buzzer works
    ESP_LOGI(TAG, "Playing test tone...");
    geiger_test_tone(g_geiger, 500);

    return ESP_OK;
}

static esp_err_t init_led(void) {
    ESP_LOGI(TAG, "Initializing LED effects on GPIO%d...", APP_LED_GPIO);

    led_effects_config_t config = {
        .gpio = APP_LED_GPIO,
        .led_count = APP_LED_COUNT,
        .max_brightness = 64,  // 25% brightness
    };

    esp_err_t ret = led_effects_init(&config, &g_led);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LED init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // Start with blue breathing animation (warmup indicator)
    led_effects_set_mode(g_led, LED_MODE_BREATHE);
    led_effects_set_color(g_led, 0, 100, 255);  // Blue
    led_effects_set_speed(g_led, 2000);

    return ESP_OK;
}

static esp_err_t init_alert(void) {
    ESP_LOGI(TAG, "Initializing alert system...");

    alert_config_t config = {
        .threshold_low = ALERT_THRESHOLD_LOW,
        .threshold_medium = ALERT_THRESHOLD_MEDIUM,
        .threshold_high = ALERT_THRESHOLD_HIGH,
        .threshold_critical = ALERT_THRESHOLD_CRITICAL,
        .hysteresis_ppm = ALERT_HYSTERESIS_PPM,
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
    if (g_display == NULL) {
        ESP_LOGW(TAG, "Skipping UI init - no display");
        g_ui = NULL;
        return ESP_OK;
    }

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

    // Trigger startup glitch for boot screen (1 second)
    cyber_ui_trigger_glitch(g_ui, 150, 1000);

    return ESP_OK;
}

static esp_err_t init_battery(void) {
    ESP_LOGI(TAG, "Initializing battery monitor...");

    battery_config_t config = {
        .adc_gpio = APP_BATTERY_GPIO,
        .adc_unit = APP_BATTERY_ADC_UNIT,
        .adc_atten = APP_BATTERY_ADC_ATTEN,
        .voltage_divider_ratio = BATTERY_VOLTAGE_DIVIDER,
        .voltage_full = BATTERY_VOLTAGE_FULL,
        .voltage_empty = BATTERY_VOLTAGE_EMPTY,
        .low_threshold_percent = BATTERY_LOW_PERCENT,
        .critical_threshold_percent = BATTERY_CRITICAL_PERCENT,
        .on_low_battery = on_battery_low,
        .user_data = NULL,
    };

    esp_err_t ret = battery_init(&config, &g_battery);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Battery init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initial reading
    uint8_t percent = battery_get_percent(g_battery);
    ESP_LOGI(TAG, "Battery: %d%% (%.2fV)", percent, battery_read_voltage(g_battery));

    state_lock();
    g_state.battery_percent = percent;
    state_unlock();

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
    ESP_ERROR_CHECK(init_battery());

    ESP_LOGI(TAG, "Hardware initialized");

    // Create tasks
    // Sensor task - high priority, runs on core 0
    xTaskCreatePinnedToCore(sensor_task, "sensor", 4096, NULL, 5, NULL, 0);

    // Display task - medium priority, runs on core 0
    xTaskCreatePinnedToCore(display_task, "display", 8192, NULL, 4, NULL, 0);

    // LED task - lower priority
    xTaskCreatePinnedToCore(led_task, "led", 4096, NULL, 3, NULL, 0);

    // Warmup task - one-shot, medium priority
    xTaskCreate(warmup_task, "warmup", 4096, NULL, 4, NULL);

    // Battery task - low priority, runs infrequently
    xTaskCreate(battery_task, "battery", 4096, NULL, 2, NULL);

    ESP_LOGI(TAG, "Tasks started");
    ESP_LOGI(TAG, "Free heap after init: %lu bytes", esp_get_free_heap_size());
}
