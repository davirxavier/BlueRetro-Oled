#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "ssd1306.h"

#define OLED_ICON_WIDTH 8
#define OLED_ICON_WIDTH_WIDE 16
#define OLED_ICON_HEIGHT 8

static const uint8_t oled_icon_settings_8[] = {
    0x18,
    0x5A,
    0x3C,
    0xE7,
    0xE7,
    0x3C,
    0x5A,
    0x18
};

// Battery outline: width 16, height 8 (MSB = left, LSB = right)
// Top/bottom bar: 0x7F, 0xF8 (cols 1..12)
// Side walls:     0x40, 0x08 (col 1 and col 12)
// 1px inner pad:  col 2 and col 11 always 0
// Fillable bar:   cols 3..10 (8 pixels wide: 2px per 25% step)

static const uint8_t oled_icon_battery_0_16[] = {
    0x00, 0x00,
    0x7F, 0xF8,
    0x40, 0x08,
    0x40, 0x08,
    0x40, 0x08,
    0x40, 0x08,
    0x7F, 0xF8,
    0x00, 0x00
};

static const uint8_t oled_icon_battery_25_16[] = {
    0x00, 0x00,
    0x7F, 0xF8,
    0x40, 0x08,
    0x58, 0x08,
    0x58, 0x08,
    0x40, 0x08,
    0x7F, 0xF8,
    0x00, 0x00
};

static const uint8_t oled_icon_battery_50_16[] = {
    0x00, 0x00,
    0x7F, 0xF8,
    0x40, 0x08,
    0x5E, 0x08,
    0x5E, 0x08,
    0x40, 0x08,
    0x7F, 0xF8,
    0x00, 0x00
};

static const uint8_t oled_icon_battery_75_16[] = {
    0x00, 0x00,
    0x7F, 0xF8,
    0x40, 0x08,
    0x5F, 0x88,
    0x5F, 0x88,
    0x40, 0x08,
    0x7F, 0xF8,
    0x00, 0x00
};

static const uint8_t oled_icon_battery_100_16[] = {
    0x00, 0x00,
    0x7F, 0xF8,
    0x40, 0x08,
    0x5F, 0xE8,
    0x5F, 0xE8,
    0x40, 0x08,
    0x7F, 0xF8,
    0x00, 0x00
};

static const uint8_t oled_icon_bt_8[] = {
    0x18,
    0x14,
    0x32,
    0x1C,
    0x1C,
    0x32,
    0x14,
    0x18
};

static const uint8_t oled_icon_loading_0_8[] = {
    0x3C,
    0x42,
    0x80,
    0x81,
    0x81,
    0x81,
    0x42,
    0x3C
};

static const uint8_t oled_icon_loading_1_8[] = {
    0x3C,
    0x42,
    0x81,
    0x81,
    0x81,
    0x81,
    0x42,
    0x30
};

static const uint8_t oled_icon_loading_2_8[] = {
    0x3C,
    0x42,
    0x81,
    0x81,
    0x81,
    0x01,
    0x02,
    0x3C
};

static const uint8_t oled_icon_loading_3_8[] = {
    0x0C,
    0x02,
    0x81,
    0x81,
    0x81,
    0x81,
    0x42,
    0x3C
};

static esp_err_t oled_draw_icon_int(ssd1306_handle_t display, int x, int y, int width, int height, const uint8_t *bitmap, bool color, uint8_t scale)
{
    if (display == NULL || bitmap == NULL || width <= 0 || height <= 0 || scale == 0)
        return ESP_ERR_INVALID_ARG;

    int bytes_per_row = (width + 7) / 8;

    for (int py = 0; py < height; py++)
    {
        for (int px = 0; px < width; px++)
        {
            int byte_index = py * bytes_per_row + px / 8;
            int bit_index = 7 - (px % 8);
            bool pixel = (bitmap[byte_index] >> bit_index) & 1;

            if (!pixel)
                continue;

            esp_err_t err = ssd1306_draw_rect(display, x + px * scale, y + py * scale, scale, scale, color);
            if (err != ESP_OK)
                return err;
        }
    }

    return ESP_OK;
}

inline esp_err_t oled_draw_icon(ssd1306_handle_t display, int x, int y, const uint8_t *bitmap, bool color, uint8_t scale)
{
    return oled_draw_icon_int(display, x, y, OLED_ICON_WIDTH, OLED_ICON_HEIGHT, bitmap, color, scale);
}

inline esp_err_t oled_draw_icon_wide(ssd1306_handle_t display, int x, int y, const uint8_t *bitmap, bool color, uint8_t scale)
{
    return oled_draw_icon_int(display, x, y, OLED_ICON_WIDTH_WIDE, OLED_ICON_HEIGHT, bitmap, color, scale);
}