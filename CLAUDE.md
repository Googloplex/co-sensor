# CLAUDE.md - AI Assistant Context

## Project Overview
CO-Sensor is an ESP32-S3 based portable carbon monoxide detector with cyberpunk aesthetics.

## Quick Reference

### Hardware Pinout
```
GPIO4  - ADC (Battery voltage via divider)
GPIO8  - I2C SDA (OLED)
GPIO9  - I2C SCL (OLED)
GPIO12 - ADC (MQ-7 sensor, ADC2)
GPIO14 - PWM (Piezo buzzer)
GPIO48 - RMT (WS2812 LED)
```

### Build Commands
```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COM3 flash monitor
```

### Key Files
- `main/main.c` - Application entry, FreeRTOS tasks
- `main/app_config.h` - **ALL configuration in one place** (GPIO, thresholds, timing)
- `components/*/` - Hardware drivers and logic

## Architecture

### Task Structure (FreeRTOS)
```
Main Task (core 0):
├── sensor_task     - MQ-7 reading @ 100ms
├── display_task    - OLED update @ 33ms (30 FPS)
├── led_task        - WS2812 effects @ 20ms
├── battery_task    - Battery check @ 5000ms
└── warmup_task     - One-shot warmup countdown

Audio (esp_timer):
└── geiger_timer    - Poisson-distributed click generation
```

### Alert Levels

**High Sensitivity Mode** (ALERT_HIGH_SENSITIVITY=1):
```c
ALERT_SAFE     // 0-4 ppm     - Green breathe
ALERT_LOW      // 5-14 ppm    - Yellow breathe
ALERT_MEDIUM   // 15-49 ppm   - Orange pulse
ALERT_HIGH     // 50-149 ppm  - Red strobe
ALERT_CRITICAL // ≥150 ppm    - Red fast strobe
ALERT_WARMUP   // Sensor warming up - Blue breathe
```

**Standard Mode** (ALERT_HIGH_SENSITIVITY=0):
```c
ALERT_SAFE     // 0-9 ppm
ALERT_LOW      // 10-35 ppm
ALERT_MEDIUM   // 36-100 ppm
ALERT_HIGH     // 101-400 ppm
ALERT_CRITICAL // >400 ppm
```

## Configuration (app_config.h)

All settings are in `main/app_config.h`. No menuconfig needed.

### Key Macros
```c
// Sensitivity mode
#define ALERT_HIGH_SENSITIVITY  1       // 1=sensitive, 0=standard

// Dynamic geiger: clicks scale with ppm value (not just level)
#define GEIGER_DYNAMIC_RATE     1       // 1=enable, 0=disable

// Hysteresis to prevent alert level bouncing
#define ALERT_HYSTERESIS_PPM    2.0f

// Geiger click rates (clicks per second)
#define GEIGER_RATE_SAFE        0.2f
#define GEIGER_RATE_LOW         2.0f
#define GEIGER_RATE_MEDIUM      8.0f
#define GEIGER_RATE_HIGH        25.0f
#define GEIGER_RATE_CRITICAL    60.0f

// Simulation mode for testing without hardware
#define APP_SIMULATE_SENSOR     0       // 1=fake values, 0=real sensor
```

## Component APIs

### MQ-7 Sensor (`components/mq7/`)
```c
mq7_config_t config = {
    .adc_gpio = APP_MQ7_GPIO,
    .adc_unit = APP_MQ7_ADC_UNIT,
    .adc_atten = APP_MQ7_ADC_ATTEN,
    .warmup_time_sec = APP_WARMUP_TIME_SEC,
    .r_load_kohm = 10.0f,
    .simulate = false,
};
mq7_init(&config, &handle);

float ppm = mq7_read_ppm(handle);
bool warming = mq7_is_warming_up(handle);
```

### Geiger Audio (`components/geiger_audio/`)
```c
geiger_config_t config = {
    .gpio = APP_BUZZER_GPIO,
    .click_freq_hz = GEIGER_CLICK_FREQ_HZ,
    .click_duration_us = GEIGER_CLICK_DURATION_US,
};
geiger_init(&config, &handle);

geiger_enable(handle, true);
geiger_set_rate(handle, 15.0f);  // Clicks per second
geiger_click(handle);             // Manual trigger
geiger_test_tone(handle, 500);    // Test tone in ms
```

### LED Effects (`components/led_effects/`)
```c
led_effects_config_t config = {
    .gpio = APP_LED_GPIO,
    .led_count = APP_LED_COUNT,
    .max_brightness = 64,
};
led_effects_init(&config, &handle);

led_effects_set_mode(handle, LED_MODE_BREATHE);
led_effects_set_color(handle, 255, 0, 0);  // RGB
led_effects_set_speed(handle, 2000);       // Period in ms
led_effects_update(handle);                // Call in task loop

// Modes: LED_MODE_OFF, LED_MODE_SOLID, LED_MODE_BREATHE,
//        LED_MODE_PULSE, LED_MODE_STROBE
```

### Battery Monitor (`components/battery/`)
```c
battery_config_t config = {
    .adc_gpio = APP_BATTERY_GPIO,
    .adc_unit = APP_BATTERY_ADC_UNIT,
    .adc_atten = APP_BATTERY_ADC_ATTEN,
    .voltage_divider_ratio = BATTERY_VOLTAGE_DIVIDER,
    .voltage_full = BATTERY_VOLTAGE_FULL,
    .voltage_empty = BATTERY_VOLTAGE_EMPTY,
    .low_threshold_percent = BATTERY_LOW_PERCENT,
    .critical_threshold_percent = BATTERY_CRITICAL_PERCENT,
    .on_low_battery = on_battery_low_callback,
};
battery_init(&config, &handle);

float voltage = battery_read_voltage(handle);
uint8_t percent = battery_get_percent(handle);
battery_update(handle);  // Check thresholds, call callbacks
```

### Cyber UI (`components/cyber_ui/`)
```c
cyber_ui_config_t config = {
    .display = display_handle,
    .enable_glitch = true,
    .enable_scanlines = true,
};
cyber_ui_init(&config, &handle);

cyber_ui_show_boot(handle);
cyber_ui_show_warmup(handle, seconds_left, progress);
cyber_ui_show_main(handle, ppm, level);
cyber_ui_show_alert(handle, ppm, level);
cyber_ui_set_battery(handle, percent);
cyber_ui_trigger_glitch(handle, 200, 100);  // Intensity, duration_ms
```

## UI Features

- PPM display with 1 decimal place for values < 100 (e.g., "5.2")
- Battery percentage shown left of battery icon
- Full-width waveform graph (128 samples)
- Glitch effects on critical alerts
- Scanline CRT effect

## Debugging

### Serial Log Tags
```
CO_MAIN     - Main application
MQ7         - Sensor: RAW, voltage, Rs, R0, ratio, ppm
GEIGER      - Audio clicks
LED_FX      - LED effects
CO_ALERT    - Level changes
CO_DISPLAY  - UI updates
```

### Debug Output (every 1 second)
```
MQ7: RAW=100 V=85mV Rs=378.1k R0=10.0k ratio=37.82 ppm=0.5
CO_SENSOR: CO: 0.5 ppm (level: 0)
```

## Testing Without Hardware

Set in `app_config.h`:
```c
#define APP_SIMULATE_SENSOR     1
```

This generates random CO readings to test UI and alerts.

## Common Issues

### Buzzer too quiet
- Passive piezo needs transistor amplifier for loud sound
- Try different frequencies (1-4kHz range)
- Increase `GEIGER_CLICK_DURATION_US`

### Sensor shows 0 ppm
- Check `r_load_kohm` is set (not 0)
- Wait for warmup to complete
- Check ADC GPIO and unit match hardware

### Alert level bouncing
- Increase `ALERT_HYSTERESIS_PPM` (default 2.0)
- This is expected behavior near threshold boundaries
