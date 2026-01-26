/**
 * @file ssd1309.c
 * @brief SSD1309 OLED display driver implementation
 */

#include "ssd1309.h"
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"

static const char *TAG = "SSD1309";

// =============================================================================
// SSD1309 Commands
// =============================================================================

#define SSD1309_CMD_SET_CONTRAST        0x81
#define SSD1309_CMD_DISPLAY_ALL_ON_RESUME   0xA4
#define SSD1309_CMD_DISPLAY_ALL_ON      0xA5
#define SSD1309_CMD_NORMAL_DISPLAY      0xA6
#define SSD1309_CMD_INVERT_DISPLAY      0xA7
#define SSD1309_CMD_DISPLAY_OFF         0xAE
#define SSD1309_CMD_DISPLAY_ON          0xAF
#define SSD1309_CMD_SET_DISPLAY_OFFSET  0xD3
#define SSD1309_CMD_SET_COM_PINS        0xDA
#define SSD1309_CMD_SET_VCOM_DETECT     0xDB
#define SSD1309_CMD_SET_DISPLAY_CLOCK_DIV   0xD5
#define SSD1309_CMD_SET_PRECHARGE       0xD9
#define SSD1309_CMD_SET_MULTIPLEX       0xA8
#define SSD1309_CMD_SET_LOW_COLUMN      0x00
#define SSD1309_CMD_SET_HIGH_COLUMN     0x10
#define SSD1309_CMD_SET_START_LINE      0x40
#define SSD1309_CMD_MEMORY_MODE         0x20
#define SSD1309_CMD_COLUMN_ADDR         0x21
#define SSD1309_CMD_PAGE_ADDR           0x22
#define SSD1309_CMD_COM_SCAN_INC        0xC0
#define SSD1309_CMD_COM_SCAN_DEC        0xC8
#define SSD1309_CMD_SEG_REMAP           0xA0
#define SSD1309_CMD_CHARGE_PUMP         0x8D
#define SSD1309_CMD_DEACTIVATE_SCROLL   0x2E
#define SSD1309_CMD_ACTIVATE_SCROLL     0x2F

// I2C control bytes
#define SSD1309_CTRL_CMD_SINGLE     0x80
#define SSD1309_CTRL_CMD_STREAM     0x00
#define SSD1309_CTRL_DATA_STREAM    0x40

// =============================================================================
// Internal structure
// =============================================================================

struct ssd1309 {
    i2c_port_t i2c_port;
    uint8_t i2c_addr;
    uint8_t width;
    uint8_t height;
    uint8_t pages;
    uint8_t *buffer;
    size_t buffer_size;
    bool inverted;
};

// =============================================================================
// Static helpers
// =============================================================================

static esp_err_t ssd1309_write_cmd(ssd1309_handle_t handle, uint8_t cmd)
{
    uint8_t data[2] = {SSD1309_CTRL_CMD_SINGLE, cmd};
    return i2c_master_write_to_device(handle->i2c_port, handle->i2c_addr,
                                      data, sizeof(data), pdMS_TO_TICKS(100));
}

static esp_err_t ssd1309_write_cmd_list(ssd1309_handle_t handle, const uint8_t *cmds, size_t len)
{
    esp_err_t ret = ESP_OK;
    for (size_t i = 0; i < len && ret == ESP_OK; i++) {
        ret = ssd1309_write_cmd(handle, cmds[i]);
    }
    return ret;
}

// =============================================================================
// Public API
// =============================================================================

esp_err_t ssd1309_init(const ssd1309_config_t *config, ssd1309_handle_t *handle)
{
    if (!config || !handle) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret;

    // Allocate handle
    struct ssd1309 *dev = calloc(1, sizeof(struct ssd1309));
    if (!dev) {
        return ESP_ERR_NO_MEM;
    }

    dev->i2c_port = config->i2c_port;
    dev->i2c_addr = config->i2c_addr;
    dev->width = config->width ? config->width : SSD1309_WIDTH;
    dev->height = config->height ? config->height : SSD1309_HEIGHT;
    dev->pages = dev->height / 8;
    dev->buffer_size = dev->width * dev->pages;
    dev->inverted = false;

    // Allocate framebuffer
    dev->buffer = calloc(1, dev->buffer_size);
    if (!dev->buffer) {
        free(dev);
        return ESP_ERR_NO_MEM;
    }

    // Configure I2C
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = config->sda_gpio,
        .scl_io_num = config->scl_gpio,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = config->i2c_freq_hz,
    };

    ret = i2c_param_config(config->i2c_port, &conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C param config failed");
        free(dev->buffer);
        free(dev);
        return ret;
    }

    ret = i2c_driver_install(config->i2c_port, I2C_MODE_MASTER, 0, 0, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver install failed");
        free(dev->buffer);
        free(dev);
        return ret;
    }

    *handle = dev;

    // Display initialization sequence for SSD1309
    static const uint8_t init_cmds[] = {
        SSD1309_CMD_DISPLAY_OFF,
        SSD1309_CMD_SET_DISPLAY_CLOCK_DIV, 0x80,
        SSD1309_CMD_SET_MULTIPLEX, 0x3F,            // 64 lines
        SSD1309_CMD_SET_DISPLAY_OFFSET, 0x00,
        SSD1309_CMD_SET_START_LINE | 0x00,
        SSD1309_CMD_CHARGE_PUMP, 0x14,              // Enable charge pump
        SSD1309_CMD_MEMORY_MODE, 0x00,              // Horizontal addressing
        SSD1309_CMD_SEG_REMAP,                      // Normal horizontal
        SSD1309_CMD_COM_SCAN_DEC,                   // Flip vertically only
        SSD1309_CMD_SET_COM_PINS, 0x12,
        SSD1309_CMD_SET_CONTRAST, 0xCF,
        SSD1309_CMD_SET_PRECHARGE, 0xF1,
        SSD1309_CMD_SET_VCOM_DETECT, 0x40,
        SSD1309_CMD_DISPLAY_ALL_ON_RESUME,
        SSD1309_CMD_NORMAL_DISPLAY,
        SSD1309_CMD_DEACTIVATE_SCROLL,
        SSD1309_CMD_DISPLAY_ON
    };

    ret = ssd1309_write_cmd_list(dev, init_cmds, sizeof(init_cmds));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Display init failed");
        i2c_driver_delete(config->i2c_port);
        free(dev->buffer);
        free(dev);
        *handle = NULL;
        return ret;
    }

    ESP_LOGI(TAG, "SSD1309 initialized (%dx%d)", dev->width, dev->height);
    return ESP_OK;
}

esp_err_t ssd1309_deinit(ssd1309_handle_t handle)
{
    if (!handle) {
        return ESP_ERR_INVALID_ARG;
    }

    ssd1309_power(handle, false);
    i2c_driver_delete(handle->i2c_port);
    free(handle->buffer);
    free(handle);
    return ESP_OK;
}

void ssd1309_clear(ssd1309_handle_t handle)
{
    if (handle && handle->buffer) {
        memset(handle->buffer, 0, handle->buffer_size);
    }
}

void ssd1309_fill(ssd1309_handle_t handle, ssd1309_color_t color)
{
    if (handle && handle->buffer) {
        memset(handle->buffer, color == SSD1309_COLOR_WHITE ? 0xFF : 0x00,
               handle->buffer_size);
    }
}

esp_err_t ssd1309_update(ssd1309_handle_t handle)
{
    if (!handle) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret;

    // Set column address range
    uint8_t col_cmd[] = {SSD1309_CMD_COLUMN_ADDR, 0, (uint8_t)(handle->width - 1)};
    for (int i = 0; i < 3; i++) {
        ret = ssd1309_write_cmd(handle, col_cmd[i]);
        if (ret != ESP_OK) return ret;
    }

    // Set page address range
    uint8_t page_cmd[] = {SSD1309_CMD_PAGE_ADDR, 0, (uint8_t)(handle->pages - 1)};
    for (int i = 0; i < 3; i++) {
        ret = ssd1309_write_cmd(handle, page_cmd[i]);
        if (ret != ESP_OK) return ret;
    }

    // Send framebuffer in chunks
    const size_t chunk_size = 128;
    uint8_t *data = malloc(chunk_size + 1);
    if (!data) return ESP_ERR_NO_MEM;

    data[0] = SSD1309_CTRL_DATA_STREAM;

    for (size_t offset = 0; offset < handle->buffer_size; offset += chunk_size) {
        size_t len = handle->buffer_size - offset;
        if (len > chunk_size) len = chunk_size;

        memcpy(data + 1, handle->buffer + offset, len);
        ret = i2c_master_write_to_device(handle->i2c_port, handle->i2c_addr,
                                         data, len + 1, pdMS_TO_TICKS(100));
        if (ret != ESP_OK) {
            free(data);
            return ret;
        }
    }

    free(data);
    return ESP_OK;
}

esp_err_t ssd1309_set_brightness(ssd1309_handle_t handle, uint8_t brightness)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    esp_err_t ret = ssd1309_write_cmd(handle, SSD1309_CMD_SET_CONTRAST);
    if (ret == ESP_OK) {
        ret = ssd1309_write_cmd(handle, brightness);
    }
    return ret;
}

esp_err_t ssd1309_invert(ssd1309_handle_t handle, bool invert)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    handle->inverted = invert;
    return ssd1309_write_cmd(handle, invert ? SSD1309_CMD_INVERT_DISPLAY
                                            : SSD1309_CMD_NORMAL_DISPLAY);
}

esp_err_t ssd1309_power(ssd1309_handle_t handle, bool on)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    return ssd1309_write_cmd(handle, on ? SSD1309_CMD_DISPLAY_ON
                                        : SSD1309_CMD_DISPLAY_OFF);
}

// =============================================================================
// Drawing primitives
// =============================================================================

void ssd1309_draw_pixel(ssd1309_handle_t handle, int16_t x, int16_t y, ssd1309_color_t color)
{
    if (!handle || x < 0 || x >= handle->width || y < 0 || y >= handle->height) {
        return;
    }

    size_t idx = x + (y / 8) * handle->width;
    uint8_t bit = 1 << (y % 8);

    switch (color) {
        case SSD1309_COLOR_WHITE:
            handle->buffer[idx] |= bit;
            break;
        case SSD1309_COLOR_BLACK:
            handle->buffer[idx] &= ~bit;
            break;
        case SSD1309_COLOR_INVERT:
            handle->buffer[idx] ^= bit;
            break;
    }
}

bool ssd1309_get_pixel(ssd1309_handle_t handle, int16_t x, int16_t y)
{
    if (!handle || x < 0 || x >= handle->width || y < 0 || y >= handle->height) {
        return false;
    }
    size_t idx = x + (y / 8) * handle->width;
    return (handle->buffer[idx] >> (y % 8)) & 1;
}

void ssd1309_draw_hline(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t w, ssd1309_color_t color)
{
    for (int16_t i = 0; i < w; i++) {
        ssd1309_draw_pixel(handle, x + i, y, color);
    }
}

void ssd1309_draw_vline(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t h, ssd1309_color_t color)
{
    for (int16_t i = 0; i < h; i++) {
        ssd1309_draw_pixel(handle, x, y + i, color);
    }
}

void ssd1309_draw_line(ssd1309_handle_t handle, int16_t x0, int16_t y0, int16_t x1, int16_t y1, ssd1309_color_t color)
{
    int16_t dx = abs(x1 - x0);
    int16_t dy = -abs(y1 - y0);
    int16_t sx = x0 < x1 ? 1 : -1;
    int16_t sy = y0 < y1 ? 1 : -1;
    int16_t err = dx + dy;

    while (1) {
        ssd1309_draw_pixel(handle, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int16_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void ssd1309_draw_rect(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t w, int16_t h, ssd1309_color_t color)
{
    ssd1309_draw_hline(handle, x, y, w, color);
    ssd1309_draw_hline(handle, x, y + h - 1, w, color);
    ssd1309_draw_vline(handle, x, y, h, color);
    ssd1309_draw_vline(handle, x + w - 1, y, h, color);
}

void ssd1309_fill_rect(ssd1309_handle_t handle, int16_t x, int16_t y, int16_t w, int16_t h, ssd1309_color_t color)
{
    for (int16_t i = 0; i < h; i++) {
        ssd1309_draw_hline(handle, x, y + i, w, color);
    }
}

void ssd1309_draw_circle(ssd1309_handle_t handle, int16_t x0, int16_t y0, int16_t r, ssd1309_color_t color)
{
    int16_t f = 1 - r;
    int16_t ddF_x = 1;
    int16_t ddF_y = -2 * r;
    int16_t x = 0;
    int16_t y = r;

    ssd1309_draw_pixel(handle, x0, y0 + r, color);
    ssd1309_draw_pixel(handle, x0, y0 - r, color);
    ssd1309_draw_pixel(handle, x0 + r, y0, color);
    ssd1309_draw_pixel(handle, x0 - r, y0, color);

    while (x < y) {
        if (f >= 0) {
            y--;
            ddF_y += 2;
            f += ddF_y;
        }
        x++;
        ddF_x += 2;
        f += ddF_x;

        ssd1309_draw_pixel(handle, x0 + x, y0 + y, color);
        ssd1309_draw_pixel(handle, x0 - x, y0 + y, color);
        ssd1309_draw_pixel(handle, x0 + x, y0 - y, color);
        ssd1309_draw_pixel(handle, x0 - x, y0 - y, color);
        ssd1309_draw_pixel(handle, x0 + y, y0 + x, color);
        ssd1309_draw_pixel(handle, x0 - y, y0 + x, color);
        ssd1309_draw_pixel(handle, x0 + y, y0 - x, color);
        ssd1309_draw_pixel(handle, x0 - y, y0 - x, color);
    }
}

void ssd1309_fill_circle(ssd1309_handle_t handle, int16_t x0, int16_t y0, int16_t r, ssd1309_color_t color)
{
    ssd1309_draw_vline(handle, x0, y0 - r, 2 * r + 1, color);

    int16_t f = 1 - r;
    int16_t ddF_x = 1;
    int16_t ddF_y = -2 * r;
    int16_t x = 0;
    int16_t y = r;

    while (x < y) {
        if (f >= 0) {
            y--;
            ddF_y += 2;
            f += ddF_y;
        }
        x++;
        ddF_x += 2;
        f += ddF_x;

        ssd1309_draw_vline(handle, x0 + x, y0 - y, 2 * y + 1, color);
        ssd1309_draw_vline(handle, x0 - x, y0 - y, 2 * y + 1, color);
        ssd1309_draw_vline(handle, x0 + y, y0 - x, 2 * x + 1, color);
        ssd1309_draw_vline(handle, x0 - y, y0 - x, 2 * x + 1, color);
    }
}

void ssd1309_draw_bitmap(ssd1309_handle_t handle, int16_t x, int16_t y,
                         const uint8_t *bitmap, int16_t w, int16_t h,
                         ssd1309_color_t color)
{
    if (!handle || !bitmap) return;

    int16_t byte_width = (w + 7) / 8;
    uint8_t byte = 0;

    for (int16_t j = 0; j < h; j++) {
        for (int16_t i = 0; i < w; i++) {
            if (i & 7) {
                byte <<= 1;
            } else {
                byte = bitmap[j * byte_width + i / 8];
            }
            if (byte & 0x80) {
                ssd1309_draw_pixel(handle, x + i, y + j, color);
            }
        }
    }
}
