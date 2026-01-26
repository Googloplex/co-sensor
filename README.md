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
- **Geiger Counter Audio** - Clicking sounds proportional to CO level
- **Cyberpunk OLED UI** - Transparent display with futuristic animations
- **RGB Status LED** - Color-coded danger levels with breathing effects
- **Portable** - 18650 battery powered, ~8h runtime

## Hardware

| Component | Model | Connection |
|-----------|-------|------------|
| MCU | ESP32-S3 | - |
| Display | SSD1309 1.51" OLED | I2C (SDA:GPIO8, SCL:GPIO9) |
| CO Sensor | MQ-7 | ADC (GPIO12) |
| LED | WS2812B | GPIO38 |
| Buzzer | Passive Piezo | PWM (GPIO19) |
| Battery | 18650 3.7V 1200mAh | via 5V step-up |

## Danger Levels

```
 PPM     Level      LED          Audio
──────────────────────────────────────────
 0-9     SAFE       green breath silent
 10-35   LOW        yellow pulse slow clicks
 36-100  MEDIUM     orange pulse medium clicks
 101-400 HIGH       red fast     rapid clicks
 >400    CRITICAL   red strobe   continuous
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

### Configuration
```bash
idf.py menuconfig
# Navigate to: CO-Sensor Configuration
```

## Project Structure

```
co-sensor/
├── main/
│   ├── main.c             # FreeRTOS tasks, event handling
│   ├── app_config.h       # GPIO pins, timing constants
│   └── Kconfig.projbuild  # Menuconfig options
├── components/
│   ├── ssd1309/           # I2C OLED driver (128x64)
│   ├── mq7/               # CO sensor with ADC calibration
│   ├── geiger_audio/      # Poisson-distributed click audio
│   ├── cyber_ui/          # Cyberpunk UI with glitch effects
│   ├── led_effects/       # WS2812 breathing/pulse/strobe
│   └── alert_system/      # Level management with callbacks
├── SPEC.md                # Technical specification
├── CLAUDE.md              # AI assistant context
└── DEVFLOW.md             # Development checklist
```

## Simulation Mode

For testing without hardware, enable simulation in menuconfig:

```bash
idf.py menuconfig
# CO-Sensor Configuration -> Enable sensor simulation
```

This generates random CO readings to test the UI and alert system.

## UI Preview

```
┌──────────────────────────────┐
│ ▓▓▓▓▓▓▓░░░ BAT 78%    02:15 │
│──────────────────────────────│
│                              │
│        ▄▀▀▀▀▀▀▀▀▄           │
│       █  35 PPM  █           │
│        ▀▄▄▄▄▄▄▄▄▀           │
│                              │
│  [▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░]  │
│   SAFE  LOW  MED  HIGH CRIT │
│──────────────────────────────│
│ ▸ CO LEVEL: LOW              │
│ ▸ STATUS: MONITORING         │
└──────────────────────────────┘
```

## Calibration

1. Power on in clean air environment
2. Wait 60s for sensor warmup
3. Baseline is auto-calibrated
4. Stored in NVS for next boot

## Safety Notice

This device is for educational purposes. Do not rely on it as your sole CO detector. Always use certified CO alarms for life safety applications.

## License

MIT License - See LICENSE file
