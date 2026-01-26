# Development Flow - CO-Sensor

## Phase 1: Project Setup
- [x] Create project structure
- [x] Write SPEC.md
- [x] Write README.md
- [x] Write CLAUDE.md
- [x] Configure CMakeLists.txt
- [x] Configure sdkconfig.defaults
- [ ] Create partition table (using default)

## Phase 2: Hardware Drivers

### 2.1 MQ-7 CO Sensor Driver
- [x] ADC initialization (GPIO12)
- [x] Raw voltage reading
- [x] Rs/R0 calculation
- [x] PPM conversion curve
- [x] Calibration routine
- [x] NVS storage for calibration
- [x] Warmup timer (60s)
- [x] Moving average filter
- [x] Simulation mode for testing

### 2.2 SSD1309 OLED Driver
- [x] I2C initialization (GPIO8/9)
- [x] Display initialization sequence
- [x] Framebuffer management
- [x] Basic primitives (pixel, line, rect)
- [x] Circle drawing
- [x] Buffer flush to display
- [x] Brightness control
- [x] Invert display support

### 2.3 WS2812 LED Driver
- [x] RMT peripheral setup (GPIO38)
- [x] Color setting (RGB)
- [x] Use espressif/led_strip component

### 2.4 Piezo Buzzer Driver
- [x] LEDC PWM setup (GPIO19)
- [x] Frequency control
- [x] Click generation (short pulse)

## Phase 3: Application Components

### 3.1 Alert System
- [x] Level definitions (enum)
- [x] Threshold checking
- [x] Level change callback events
- [x] Hysteresis to prevent flickering
- [x] Level info with colors/modes

### 3.2 Geiger Audio Engine
- [x] Timer-based click scheduler (esp_timer)
- [x] Random interval calculation
- [x] Rate control (clicks/sec)
- [x] Poisson distribution for realism
- [x] Manual click trigger

### 3.3 LED Effects Engine
- [x] Breathing effect (sine wave)
- [x] Pulse effect
- [x] Strobe effect
- [x] Fade in/out effects
- [x] Effect state machine
- [x] Brightness control

### 3.4 Cyber UI Library
- [x] Font: 5x7 pixel small
- [x] Font: 8x16 pixel large
- [x] Boot/splash screen
- [x] Warmup screen with countdown
- [x] Main monitoring screen
- [x] Alert screen
- [x] Progress bar widget
- [x] Battery indicator
- [x] Scanline effect overlay
- [x] Glitch effect (random)
- [x] Hazard icon

## Phase 4: Main Application

### 4.1 Task Architecture
- [x] Sensor task (100ms loop)
- [x] Display task (33ms loop)
- [x] LED task (20ms loop)
- [x] Audio runs on esp_timer

### 4.2 System Integration
- [x] Startup sequence
- [x] Component initialization
- [x] Event routing (callback-based)
- [x] Error handling
- [ ] Watchdog setup

### 4.3 Power Management
- [x] Battery voltage reading (ADC)
- [x] Low battery warning
- [ ] Deep sleep on timeout
- [ ] Wake on button/threshold

## Phase 5: Testing & Polish

### 5.1 Unit Testing
- [ ] MQ-7 conversion accuracy
- [ ] Alert level transitions
- [ ] UI rendering

### 5.2 Integration Testing
- [ ] Full system test
- [ ] Power consumption measurement
- [ ] Battery life test

### 5.3 Polish
- [ ] Fine-tune UI animations
- [ ] Optimize geiger sound feel
- [ ] Adjust LED brightness curves

---

## Component Dependency Graph

```
                    +--------------+
                    |    main.c    |
                    +------+-------+
                           |
         +-----------------+-----------------+
         |                 |                 |
         v                 v                 v
+---------------+   +---------------+   +---------------+
| alert_system  |   |   cyber_ui    |   |  led_effects  |
+-------+-------+   +-------+-------+   +-------+-------+
        |                   |                   |
        |                   v                   |
        |           +---------------+           |
        |           |    ssd1309    |           |
        |           +---------------+           |
        |                                       |
        v                                       v
+---------------+                       +---------------+
|      mq7      |                       |   led_strip   |
+---------------+                       |   (esp-idf)   |
                                        +---------------+
        |
        v
+---------------+
| geiger_audio  |
+---------------+
```

## Library Analysis

### Available from ESP-IDF / Component Registry
| Library | Source | Notes |
|---------|--------|-------|
| led_strip | espressif/led_strip | WS2812 via RMT |
| driver/i2c | ESP-IDF | I2C master |
| driver/ledc | ESP-IDF | PWM for buzzer |
| esp_adc/adc_oneshot | ESP-IDF | ADC for MQ-7 |
| esp_adc/adc_cali | ESP-IDF | ADC calibration |
| nvs_flash | ESP-IDF | Calibration storage |
| esp_timer | ESP-IDF | Geiger timing |

### Custom Written Components
| Component | Status | Notes |
|-----------|--------|-------|
| ssd1309 | Done | I2C OLED driver with drawing primitives |
| mq7 | Done | ADC with calibration and PPM conversion |
| geiger_audio | Done | Poisson-distributed click generator |
| cyber_ui | Done | Cyberpunk UI with glitch effects |
| led_effects | Done | Breathing/pulse/strobe animations |
| alert_system | Done | Level management with callbacks |

## File Checklist

```
co-sensor/
├── CMakeLists.txt              [x]
├── sdkconfig.defaults          [x]
├── partitions.csv              [ ] (using default)
├── main/
│   ├── CMakeLists.txt          [x]
│   ├── main.c                  [x]
│   ├── app_config.h            [x]
│   ├── idf_component.yml       [x]
│   └── Kconfig.projbuild       [x]
├── components/
│   ├── ssd1309/
│   │   ├── CMakeLists.txt      [x]
│   │   ├── include/ssd1309.h   [x]
│   │   └── ssd1309.c           [x]
│   ├── mq7/
│   │   ├── CMakeLists.txt      [x]
│   │   ├── include/mq7.h       [x]
│   │   └── mq7.c               [x]
│   ├── geiger_audio/
│   │   ├── CMakeLists.txt      [x]
│   │   ├── include/geiger_audio.h [x]
│   │   └── geiger_audio.c      [x]
│   ├── cyber_ui/
│   │   ├── CMakeLists.txt      [x]
│   │   ├── include/cyber_ui.h  [x]
│   │   ├── cyber_ui.c          [x]
│   │   └── fonts/
│   │       ├── font_5x7.c      [x]
│   │       └── font_8x16.c     [x]
│   ├── led_effects/
│   │   ├── CMakeLists.txt      [x]
│   │   ├── idf_component.yml   [x]
│   │   ├── include/led_effects.h [x]
│   │   └── led_effects.c       [x]
│   ├── alert_system/
│   │   ├── CMakeLists.txt      [x]
│   │   ├── include/alert_system.h [x]
│   │   └── alert_system.c      [x]
│   └── battery/
│       ├── CMakeLists.txt      [x]
│       ├── include/battery.h   [x]
│       └── battery.c           [x]
├── SPEC.md                     [x]
├── README.md                   [x]
├── CLAUDE.md                   [x]
└── DEVFLOW.md                  [x]
```

## Next Steps

1. **Hardware Testing** - Flash to real ESP32-S3 and test with actual hardware
2. **Power Management** - Implement battery reading and deep sleep
3. **Fine-tuning** - Adjust UI animations and audio feel based on testing
4. **Enclosure** - Design 3D-printable case for the device
