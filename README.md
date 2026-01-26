# CO-Sensor

Portable carbon monoxide detector with cyberpunk-style UI and Geiger counter audio feedback.

```
   ██████╗ ██████╗       ███████╗███████╗███╗   ██╗███████╗ ██████╗ ██████╗
  ██╔════╝██╔═══██╗      ██╔════╝██╔════╝████╗  ██║██╔════╝██╔═══██╗██╔══██╗
  ██║     ██║   ██║█████╗███████╗█████╗  ██╔██╗ ██║███████╗██║   ██║██████╔╝
  ██║     ██║   ██║╚════╝╚════██║██╔══╝  ██║╚██╗██║╚════██║██║   ██║██╔══██╗
  ╚██████╗╚██████╔╝      ███████║███████╗██║ ╚████║███████║╚██████╔╝██║  ██║
   ╚═════╝ ╚═════╝       ╚══════╝╚══════╝╚═╝  ╚═══╝╚══════╝ ╚═════╝ ╚═╝  ╚═╝
```

## Features

- **MQ-7 CO Sensor** - Real-time carbon monoxide detection (0-1000 ppm)
- **Dynamic Geiger Audio** - Click rate scales smoothly with CO level
- **Cyberpunk OLED UI** - Transparent display with glitch effects and waveform graph
- **RGB Status LED** - Color-coded danger levels with breathing/strobe effects
- **Battery Monitor** - Voltage monitoring with low battery warnings
- **High Sensitivity Mode** - Lower thresholds for early detection

## Hardware

| Component | Model | Connection |
|-----------|-------|------------|
| MCU | ESP32-S3 | - |
| Display | SSD1309 1.51" OLED | I2C (SDA:GPIO8, SCL:GPIO9) |
| CO Sensor | MQ-7 | ADC2 (GPIO12) |
| LED | WS2812B | GPIO48 |
| Buzzer | Passive Piezo | PWM (GPIO14) |
| Battery | LiPo 3.7V | ADC1 (GPIO4) via voltage divider |

## Alert Levels

### High Sensitivity Mode (default)
```
 PPM       Level      LED            Audio
────────────────────────────────────────────────
 0-4       SAFE       green breathe  0.2 clicks/s
 5-14      LOW        yellow breathe 2 clicks/s
 15-49     MEDIUM     orange pulse   8 clicks/s
 50-149    HIGH       red strobe     25 clicks/s
 ≥150      CRITICAL   red fast       60 clicks/s
```

### Standard Mode
```
 0-9       SAFE
 10-35     LOW
 36-100    MEDIUM
 101-400   HIGH
 >400      CRITICAL
```

## Building

### Prerequisites
- ESP-IDF v5.1+
- Python 3.8+

### Compile & Flash
```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COM3 flash monitor
```

## Configuration

All settings are in `main/app_config.h` - no menuconfig needed!

Key options:
```c
#define ALERT_HIGH_SENSITIVITY  1    // 1=sensitive thresholds, 0=standard
#define GEIGER_DYNAMIC_RATE     1    // 1=smooth rate scaling, 0=level-based
#define ALERT_HYSTERESIS_PPM    2.0f // Prevents level bouncing
#define APP_SIMULATE_SENSOR     0    // 1=fake data for testing
```

## Project Structure

```
co-sensor/
├── main/
│   ├── main.c             # FreeRTOS tasks, event handling
│   └── app_config.h       # ALL configuration here
├── components/
│   ├── ssd1309/           # I2C OLED driver (128x64)
│   ├── mq7/               # CO sensor with ADC calibration
│   ├── geiger_audio/      # Poisson-distributed click audio
│   ├── cyber_ui/          # Cyberpunk UI with glitch effects
│   ├── led_effects/       # WS2812 breathing/pulse/strobe
│   ├── alert_system/      # Level management with hysteresis
│   └── battery/           # Battery voltage monitoring
├── CLAUDE.md              # AI assistant context / API reference
└── README.md              # This file
```

## UI Features

- PPM display with decimal precision (e.g., "5.2" not "5")
- Full-width waveform history graph (128 samples)
- Battery percentage with icon
- Glitch effects on critical alerts
- CRT scanline effect
- Color-coded status indicators

## Simulation Mode

For testing without hardware:

```c
// In app_config.h:
#define APP_SIMULATE_SENSOR     1
```

This generates random CO readings to test the UI and alert system.

## Calibration

1. Power on in clean air environment
2. Wait 60s for sensor warmup (LED changes from red to green)
3. Baseline R0 is auto-calculated
4. Stored in NVS for next boot

## Serial Debug Output

```
MQ7: RAW=100 V=85mV Rs=378.1k R0=10.0k ratio=37.82 ppm=0.5
CO_SENSOR: CO: 0.5 ppm (level: 0)
CO_ALERT: Level changed: SAFE -> LOW (5.2 ppm)
```

## Safety Notice

This device is for educational purposes. Do not rely on it as your sole CO detector. Always use certified CO alarms for life safety applications.

## License

MIT License
