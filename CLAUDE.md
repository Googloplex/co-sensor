# CLAUDE.md - AI Assistant Context

## Project Overview
CO-Sensor is an ESP32-S3 based portable carbon monoxide detector with cyberpunk aesthetics.

## Quick Reference

### Hardware Pinout
```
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
- `main/main.c` - Application entry, task creation
- `main/app_config.h` - All GPIO and timing constants
- `components/*/` - Hardware drivers and logic

## Architecture

### Task Structure (FreeRTOS)
```
Main Task (core 0):
├── sensor_task     - MQ-7 reading @ 100ms
├── display_task    - OLED update @ 33ms (30 FPS)
└── led_task        - WS2812 effects @ 20ms

Audio ISR (core 1):
└── geiger_timer    - Click generation
```

### Alert Levels (alert_system.h)
```c
ALERT_SAFE     // 0-9 ppm
ALERT_LOW      // 10-35 ppm
ALERT_MEDIUM   // 36-100 ppm
ALERT_HIGH     // 101-400 ppm
ALERT_CRITICAL // >400 ppm
```

## Component APIs

### MQ-7 Sensor
```c
mq7_init(gpio_num_t adc_pin);
mq7_read_ppm();           // Returns float ppm
mq7_calibrate();          // Run in clean air
mq7_is_warming_up();      // True for first 60s
```

### SSD1309 Display
```c
ssd1309_init(i2c_port_t, sda, scl);
ssd1309_clear();
ssd1309_draw_pixel(x, y, color);
ssd1309_draw_text(x, y, text, font);
ssd1309_update();         // Push buffer to display
```

### Geiger Audio
```c
geiger_init(gpio_num_t pin);
geiger_set_rate(float clicks_per_sec);
geiger_enable(bool);
```

### LED Effects
```c
led_effects_init(gpio_num_t pin);
led_set_mode(LED_BREATHE | LED_PULSE | LED_STROBE);
led_set_color(r, g, b);
led_set_speed(ms);
```

### Cyber UI
```c
cyber_ui_init(ssd1309_t *display);
cyber_ui_show_main(float ppm, alert_level_t level);
cyber_ui_show_warmup(int seconds_left);
cyber_ui_set_battery(uint8_t percent);
```

## Coding Style
- ESP-IDF v5.1+ conventions
- Snake_case for functions and variables
- UPPER_CASE for constants and macros
- Component prefix: `mq7_`, `ssd1309_`, `geiger_`, etc.
- Error handling: return `esp_err_t`, use `ESP_ERROR_CHECK()`

## Common Tasks

### Add new alert level behavior
1. Edit `components/alert_system/alert_system.c`
2. Update thresholds in `alert_check_level()`
3. Add LED/audio behavior in respective components

### Modify UI layout
1. Edit `components/cyber_ui/screens/main_screen.c`
2. Use drawing primitives from `ssd1309.h`
3. Fonts in `components/cyber_ui/fonts/`

### Change sensor calibration
1. Edit `components/mq7/mq7_calibration.c`
2. Adjust `MQ7_R0_CLEAN_AIR_FACTOR`
3. Calibration stored in NVS key `mq7_r0`

## Debugging

### Serial output tags
```
CO_MAIN     - Main application
CO_SENSOR   - MQ-7 readings
CO_DISPLAY  - UI updates
CO_AUDIO    - Geiger clicks
CO_LED      - LED effects
CO_ALERT    - Level changes
```

### Enable verbose logging
```bash
idf.py menuconfig
# Component config → Log output → Default log verbosity → Verbose
```

## Testing Without Hardware
```c
// In app_config.h
#define SIMULATE_SENSOR 1  // Use random values
#define SIMULATE_DISPLAY 1 // Log to serial instead
```
