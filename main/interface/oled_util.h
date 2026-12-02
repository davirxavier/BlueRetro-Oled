#pragma once

static esp_err_t oled_draw_round_rect(ssd1306_handle_t display, int x, int y, int w, int h, int r, bool fill)
{
    if (w <= 0 || h <= 0 || r < 0) return ESP_ERR_INVALID_ARG;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;

    if (r == 0) return ssd1306_draw_rect(display, x, y, w, h, fill);

    esp_err_t err;

    if (fill)
    {
        // Central rectangle
        if ((err = ssd1306_draw_rect(display, x + r, y, w - 2 * r, h, true)) != ESP_OK) return err;
        if ((err = ssd1306_draw_rect(display, x, y + r, w, h - 2 * r, true)) != ESP_OK) return err;

        // Rounded corners using midpoint-circle algorithm
        int dx = r;
        int dy = 0;
        int d = 1 - r;

        while (dx >= dy)
        {
            // Top scanlines
            if ((err = ssd1306_draw_line(display, x + r - dx, y + r - dy, x + w - r - 1 + dx, y + r - dy, true)) != ESP_OK) return err;
            if (dy != 0 && (err = ssd1306_draw_line(display, x + r - dy, y + r - dx, x + w - r - 1 + dy, y + r - dx, true)) != ESP_OK) return err;

            // Bottom scanlines
            if ((err = ssd1306_draw_line(display, x + r - dx, y + h - r - 1 + dy, x + w - r - 1 + dx, y + h - r - 1 + dy, true)) != ESP_OK) return err;
            if (dy != 0 && (err = ssd1306_draw_line(display, x + r - dy, y + h - r - 1 + dx, x + w - r - 1 + dy, y + h - r - 1 + dx, true)) != ESP_OK) return err;

            if (d < 0)
                d += 2 * dy + 3;
            else
            {
                d += 2 * (dy - dx) + 5;
                dx--;
            }
            dy++;
        }

        return ESP_OK;
    }

    // Straight edges
    if ((err = ssd1306_draw_line(display, x + r, y, x + w - r - 1, y, true)) != ESP_OK) return err;
    if ((err = ssd1306_draw_line(display, x + r, y + h - 1, x + w - r - 1, y + h - 1, true)) != ESP_OK) return err;
    if ((err = ssd1306_draw_line(display, x, y + r, x, y + h - r - 1, true)) != ESP_OK) return err;
    if ((err = ssd1306_draw_line(display, x + w - 1, y + r, x + w - 1, y + h - r - 1, true)) != ESP_OK) return err;

    // Rounded corners using individual pixels
    int dx = r;
    int dy = 0;
    int d = 1 - r;

    while (dx >= dy)
    {
        // Top-left
        if ((err = ssd1306_draw_pixel(display, x + r - dx, y + r - dy, true)) != ESP_OK) return err;
        if ((err = ssd1306_draw_pixel(display, x + r - dy, y + r - dx, true)) != ESP_OK) return err;

        // Top-right
        if ((err = ssd1306_draw_pixel(display, x + w - r - 1 + dx, y + r - dy, true)) != ESP_OK) return err;
        if ((err = ssd1306_draw_pixel(display, x + w - r - 1 + dy, y + r - dx, true)) != ESP_OK) return err;

        // Bottom-left
        if ((err = ssd1306_draw_pixel(display, x + r - dx, y + h - r - 1 + dy, true)) != ESP_OK) return err;
        if ((err = ssd1306_draw_pixel(display, x + r - dy, y + h - r - 1 + dx, true)) != ESP_OK) return err;

        // Bottom-right
        if ((err = ssd1306_draw_pixel(display, x + w - r - 1 + dx, y + h - r - 1 + dy, true)) != ESP_OK) return err;
        if ((err = ssd1306_draw_pixel(display, x + w - r - 1 + dy, y + h - r - 1 + dx, true)) != ESP_OK) return err;

        if (d < 0)
            d += 2 * dy + 3;
        else
        {
            d += 2 * (dy - dx) + 5;
            dx--;
        }
        dy++;
    }

    return ESP_OK;
}