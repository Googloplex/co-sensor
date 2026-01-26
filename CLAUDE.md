# CLAUDE.md - AI Assistant Context

## Project Overview
CO-Sensor is an ESP32-S3 based portable carbon monoxide detector with cyberpunk aesthetics.

## Quick Reference

### Hardware Pinout
```
GPIO4  - ADC (Battery voltage via divider)
GPIO8  - I2C SDA (OLED)
GPIO9  - I2C SCL (OLED)
GPIO12 - ADC (MQ-7 sensor)
GPIO19 - PWM (Piezo buzzer)
GPIO38 - RMT (WS2812 LED)
```

### Build Commands
```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COM3 flash monitor
idf.py menuconfig  # Configure options
```

### Key Files
- `main/main.c` - Application entry, FreeRTOS tasks
- `main/app_config.h` - All GPIO and timing constants
- `components/*/` - Hardware drivers and logic

## Architecture

### Task Structure (FreeRTOS)
```
Main Task (core 0):
├── sensor_task     - MQ-7 reading @ 100ms
├── display_task    - OLED update @ 33ms (30 FPS)
└── led_task        - WS2812 effects @ 20ms

Audio (esp_timer):
└── geiger_timer    - Poisson-distributed click generation
```

### Alert Levels (alert_system.h)
```c
ALERT_SAFE     // 0-9 ppm     - Green breathe, silent
ALERT_LOW      // 10-35 ppm   - Yellow pulse, slow clicks
ALERT_MEDIUM   // 36-100 ppm  - Orange pulse, medium clicks
ALERT_HIGH     // 101-400 ppm - Red pulse, rapid clicks
ALERT_CRITICAL // >400 ppm    - Red strobe, continuous
ALERT_WARMUP   // Sensor warming up - Blue breathe
```

## Component APIs

### MQ-7 Sensor (`components/mq7/`)
```c
// Initialize with config struct
mq7_config_t config = MQ7_CONFIG_DEFAULT();
config.adc_gpio = 12;
config.simulate = true;  // For testing
mq7_init(&config, &handle);

// Read CO level
float ppm = mq7_read_ppm(handle);       // Returns 0 if warming up
bool warming = mq7_is_warming_up(handle);
uint8_t progress = mq7_get_warmup_progress(handle);

// Calibration
mq7_calibrate(handle);                   // Run in clean air
mq7_load_calibration(handle);            // Load from NVS
```

### SSD1309 Display (`components/ssd1309/`)
```c
// Initialize
ssd1309_config_t config = {
    .i2c_port = I2C_NUM_0,
    .i2c_addr = 0x3C,
    .sda_gpio = 8,
    .scl_gpio = 9,
    .width = 128,
    .height = 64,
};
ssd1309_init(&config, &handle);

// Drawing
ssd1309_clear(handle);
ssd1309_draw_pixel(handle, x, y, SSD1309_COLOR_WHITE);
ssd1309_draw_rect(handle, x, y, w, h, SSD1309_COLOR_WHITE);
ssd1309_fill_rect(handle, x, y, w, h, SSD1309_COLOR_WHITE);
ssd1309_draw_circle(handle, x, y, r, SSD1309_COLOR_WHITE);
ssd1309_update(handle);                  // Push buffer to display
```

### Geiger Audio (`components/geiger_audio/`)
```c
// Initialize
geiger_config_t config = GEIGER_CONFIG_DEFAULT();
config.gpio = 19;
config.click_freq_hz = 4000;
geiger_init(&config, &handle);

// Control
geiger_enable(handle, true);
geiger_set_rate(handle, 15.0f);          // Clicks per second
geiger_click(handle);                     // Manual trigger
```

### LED Effects (`components/led_effects/`)
```c
// Initialize
led_effects_config_t config = LED_EFFECTS_CONFIG_DEFAULT();
config.gpio = 38;
led_effects_init(&config, &handle);

// Set effect
led_effects_set_mode(handle, LED_MODE_BREATHE);
led_effects_set_color(handle, 255, 0, 0);  // RGB
led_effects_set_speed(handle, 2000);       // Period in ms

// Call in task loop
led_effects_update(handle);

// Modes: LED_MODE_OFF, LED_MODE_SOLID, LED_MODE_BREATHE,
//        LED_MODE_PULSE, LED_MODE_STROBE, LED_MODE_FADE_IN/OUT
```

### Alert System (`components/alert_system/`)
```c
// Initialize with callback
void on_level_change(alert_level_t old, alert_level_t new, void *data) {
    // Update LED/audio based on new level
}

alert_config_t config = ALERT_CONFIG_DEFAULT();
config.on_level_changed = on_level_change;
alert_init(&config, &handle);

// Update (returns true if level changed)
bool changed = alert_update(handle, ppm);
alert_level_t level = alert_get_current_level(handle);
const alert_level_info_t *info = alert_get_level_info(level);
```

### Cyber UI (`components/cyber_ui/`)
```c
// Initialize
cyber_ui_config_t config = {
    .display = display_handle,
    .enable_glitch = true,
    .enable_scanlines = true,
};
cyber_ui_init(&config, &handle);

// Show screens
cyber_ui_show_boot(handle);
cyber_ui_show_warmup(handle, seconds_left, progress);
cyber_ui_show_main(handle, ppm, level);
cyber_ui_show_alert(handle, ppm, level);

// Animation
cyber_ui_update(handle);                  // Call every frame
cyber_ui_trigger_glitch(handle, 200, 100); // Intensity, duration_ms
```

### Battery Monitor (`components/battery/`)
```c
// Initialize with voltage divider settings
battery_config_t config = {
    .adc_gpio = 4,
    .adc_unit = ADC_UNIT_1,
    .adc_atten = ADC_ATTEN_DB_12,
    .voltage_divider_ratio = 2.0f,  // 100k + 100k divider
    .voltage_full = 4.2f,
    .voltage_empty = 3.0f,
    .low_threshold_percent = 20,
    .critical_threshold_percent = 10,
    .on_low_battery = on_battery_low,  // Callback
};
battery_init(&config, &handle);

// Read battery
float voltage = battery_read_voltage(handle);
uint8_t percent = battery_get_percent(handle);
battery_state_t state = battery_get_state(handle);

// Check thresholds
bool is_low = battery_is_low(handle);
bool is_critical = battery_is_critical(handle);

// Periodic update (calls callback on state change)
battery_update(handle);
```

## Coding Style
- ESP-IDF v5.1+ conventions
- Snake_case for functions and variables
- UPPER_CASE for constants and macros
- Component prefix: `mq7_`, `ssd1309_`, `geiger_`, etc.
- Error handling: return `esp_err_t`, use `ESP_ERROR_CHECK()`
- Opaque handle pattern for all components

## Common Tasks

### Add new alert level behavior
1. Edit `components/alert_system/alert_system.c` - `level_info[]` array
2. Update `calculate_level()` function
3. Handle new level in main.c `on_alert_level_changed()` callback

### Modify UI layout
1. Edit `components/cyber_ui/cyber_ui.c`
2. Use drawing primitives from `ssd1309.h`
3. Fonts in `components/cyber_ui/fonts/` (font_5x7.c, font_8x16.c)

### Change sensor calibration
1. Edit `components/mq7/mq7.c`
2. Adjust `MQ7_R0_CLEAN_AIR_FACTOR` constant
3. Calibration stored in NVS namespace `mq7`, key `r0`

## Debugging

### Serial output tags
```
CO_MAIN     - Main application
MQ7         - Sensor readings
SSD1309     - Display operations
GEIGER      - Audio clicks
LED_FX      - LED effects
CO_ALERT    - Level changes
CYBER_UI    - UI updates
```

### Enable verbose logging
```bash
idf.py menuconfig
# Component config -> Log output -> Default log verbosity -> Verbose
```

### Enable simulation mode
```bash
idf.py menuconfig
# CO-Sensor Configuration -> Enable sensor simulation
```

## Testing Without Hardware
```c
// In menuconfig or sdkconfig.defaults:
CONFIG_CO_SENSOR_SIMULATE=y

// Or programmatically:
mq7_config_t config = MQ7_CONFIG_DEFAULT();
config.simulate = true;  // Use random values
```
