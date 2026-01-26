# Development Flow - CO-Sensor

## Phase 1: Project Setup
- [x] Create project structure
- [x] Write SPEC.md
- [x] Write README.md
- [x] Write CLAUDE.md
- [ ] Configure CMakeLists.txt
- [ ] Configure sdkconfig.defaults
- [ ] Create partition table

## Phase 2: Hardware Drivers

### 2.1 MQ-7 CO Sensor Driver
- [ ] ADC initialization (GPIO12)
- [ ] Raw voltage reading
- [ ] Rs/R0 calculation
- [ ] PPM conversion curve
- [ ] Calibration routine
- [ ] NVS storage for calibration
- [ ] Warmup timer (60s)
- [ ] Moving average filter

### 2.2 SSD1309 OLED Driver
- [ ] I2C initialization (GPIO8/9)
- [ ] Display initialization sequence
- [ ] Framebuffer management
- [ ] Basic primitives (pixel, line, rect)
- [ ] Text rendering with fonts
- [ ] Buffer flush to display
- [ ] Brightness control

### 2.3 WS2812 LED Driver
- [ ] RMT peripheral setup (GPIO38)
- [ ] Color setting (RGB)
- [ ] Use esp_led_strip component

### 2.4 Piezo Buzzer Driver
- [ ] LEDC PWM setup (GPIO19)
- [ ] Frequency control
- [ ] Click generation (short pulse)

## Phase 3: Application Components

### 3.1 Alert System
- [ ] Level definitions (enum)
- [ ] Threshold checking
- [ ] Level change events
- [ ] Hysteresis to prevent flickering

### 3.2 Geiger Audio Engine
- [ ] Timer-based click scheduler
- [ ] Random interval calculation
- [ ] Rate control (clicks/sec)
- [ ] Poisson distribution for realism

### 3.3 LED Effects Engine
- [ ] Breathing effect (sine wave)
- [ ] Pulse effect
- [ ] Strobe effect
- [ ] Color transitions
- [ ] Effect state machine

### 3.4 Cyber UI Library
- [ ] Font: 8x8 pixel monospace
- [ ] Font: 16x24 large numbers
- [ ] Main screen layout
- [ ] Warmup screen
- [ ] Progress bar widget
- [ ] Battery indicator
- [ ] Scanline effect overlay
- [ ] Glitch effect (random)
- [ ] Screen transitions

## Phase 4: Main Application

### 4.1 Task Architecture
- [ ] Sensor task (100ms loop)
- [ ] Display task (33ms loop)
- [ ] LED task (20ms loop)
- [ ] Audio runs on timer ISR

### 4.2 System Integration
- [ ] Startup sequence
- [ ] Component initialization
- [ ] Event routing between components
- [ ] Error handling
- [ ] Watchdog setup

### 4.3 Power Management
- [ ] Battery voltage reading (ADC)
- [ ] Low battery warning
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
                    ┌─────────────┐
                    │   main.c    │
                    └──────┬──────┘
                           │
         ┌─────────────────┼─────────────────┐
         │                 │                 │
         ▼                 ▼                 ▼
┌─────────────┐   ┌─────────────┐   ┌─────────────┐
│alert_system │   │  cyber_ui   │   │ led_effects │
└──────┬──────┘   └──────┬──────┘   └──────┬──────┘
       │                 │                 │
       │                 ▼                 │
       │          ┌─────────────┐          │
       │          │   ssd1309   │          │
       │          └─────────────┘          │
       │                                   │
       ▼                                   ▼
┌─────────────┐                   ┌─────────────┐
│     mq7     │                   │  led_strip  │
└─────────────┘                   │  (esp-idf)  │
                                  └─────────────┘
       │
       ▼
┌─────────────┐
│geiger_audio │
└─────────────┘
```

## Library Analysis

### Available from ESP-IDF / Component Registry
| Library | Source | Notes |
|---------|--------|-------|
| led_strip | espressif/led_strip | WS2812 via RMT |
| driver/i2c | ESP-IDF | I2C master |
| driver/ledc | ESP-IDF | PWM for buzzer |
| esp_adc/adc_oneshot | ESP-IDF | ADC for MQ-7 |
| nvs_flash | ESP-IDF | Calibration storage |
| esp_timer | ESP-IDF | Geiger timing |

### Must Write Custom
| Component | Reason |
|-----------|--------|
| ssd1309 | No good ESP-IDF component, SSD1306 libs need adaptation |
| mq7 | Sensor-specific calibration and conversion |
| geiger_audio | Custom audio effect |
| cyber_ui | Custom UI design |
| led_effects | Custom animation patterns |
| alert_system | Project-specific logic |

## File Checklist

```
co-sensor/
├── CMakeLists.txt              [ ]
├── sdkconfig.defaults          [ ]
├── partitions.csv              [ ]
├── main/
│   ├── CMakeLists.txt          [ ]
│   ├── main.c                  [ ]
│   ├── app_config.h            [ ]
│   └── idf_component.yml       [ ]
├── components/
│   ├── ssd1309/
│   │   ├── CMakeLists.txt      [ ]
│   │   ├── ssd1309.h           [ ]
│   │   ├── ssd1309.c           [ ]
│   │   └── ssd1309_cmds.h      [ ]
│   ├── mq7/
│   │   ├── CMakeLists.txt      [ ]
│   │   ├── mq7.h               [ ]
│   │   ├── mq7.c               [ ]
│   │   └── mq7_calibration.c   [ ]
│   ├── geiger_audio/
│   │   ├── CMakeLists.txt      [ ]
│   │   ├── geiger_audio.h      [ ]
│   │   └── geiger_audio.c      [ ]
│   ├── cyber_ui/
│   │   ├── CMakeLists.txt      [ ]
│   │   ├── cyber_ui.h          [ ]
│   │   ├── cyber_ui.c          [ ]
│   │   ├── fonts/
│   │   │   ├── font_8x8.h      [ ]
│   │   │   └── font_16x24.h    [ ]
│   │   └── screens/
│   │       ├── main_screen.c   [ ]
│   │       └── warmup_screen.c [ ]
│   ├── led_effects/
│   │   ├── CMakeLists.txt      [ ]
│   │   ├── led_effects.h       [ ]
│   │   └── led_effects.c       [ ]
│   └── alert_system/
│       ├── CMakeLists.txt      [ ]
│       ├── alert_system.h      [ ]
│       └── alert_system.c      [ ]
└── docs/
    └── pinout.md               [ ]
```
