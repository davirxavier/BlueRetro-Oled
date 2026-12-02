#pragma once
#include <esp_timer.h>

#include "ssd1306.h"
#include "oled_util.h"

#include <stdint.h>
#include <stdbool.h>

#include "buzzer.h"
#include "oled_icons.h"
#include "adapter/adapter.h"



/* --------------------------------------------
 * BUTTON TEST
 * -------------------------------------------- */
#define BUTTON_WIDTH 18
#define BUTTON_HEIGHT 11
extern struct wireless_ctrl* ctrl_input;

#define OLED_TRIGGER_THRESHOLD 10

static bool oled_test_btn_pressed(uint8_t btn_id)
{
    if (ctrl_input == NULL || btn_id >= 32) return false;

    switch (btn_id)
    {
    case PAD_LM: return ctrl_input->axes[TRIG_L].value > OLED_TRIGGER_THRESHOLD || ctrl_input->axes[TRIG_L].value < -
            OLED_TRIGGER_THRESHOLD;
    case PAD_RM: return ctrl_input->axes[TRIG_R].value > OLED_TRIGGER_THRESHOLD || ctrl_input->axes[TRIG_R].value < -
            OLED_TRIGGER_THRESHOLD;
    default: return (((uint32_t)ctrl_input->btns[0].value & (UINT32_C(1) << btn_id)) != 0);
    }
}

static void oled_test_draw_btn(ssd1306_handle_t display, int x, int y, const char* label, bool pressed)
{
    oled_draw_round_rect(display, x, y, BUTTON_WIDTH, BUTTON_HEIGHT, 2, pressed);
    ssd1306_draw_text(display, x + 3, y + 2, label, !pressed);
}

void oled_draw_button_test_screen(ssd1306_handle_t display)
{
    if (display == NULL) return;

    if (ctrl_input == NULL)
    {
        ssd1306_draw_text(display, 25, 30, "NO INPUT", true);
        return;
    }

    char debug[24];
    snprintf(debug, sizeof(debug), "BTN: %08lX", (unsigned long)ctrl_input->btns[0].value);
    ssd1306_draw_text(display, 0, 0, debug, true);

    /* D-pad */
    oled_test_draw_btn(display, 8, 17, "^", oled_test_btn_pressed(PAD_LD_UP));
    oled_test_draw_btn(display, 8, 39, "v", oled_test_btn_pressed(PAD_LD_DOWN));
    oled_test_draw_btn(display, 0, 28, "<", oled_test_btn_pressed(PAD_LD_LEFT));
    oled_test_draw_btn(display, 16, 28, ">", oled_test_btn_pressed(PAD_LD_RIGHT));

    /* Left shoulder */
    int shoulder_startx = 34;
    int left_should_starty = 17;
    oled_test_draw_btn(display, shoulder_startx, left_should_starty, "LS", oled_test_btn_pressed(PAD_LS));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + 2, left_should_starty, "LM",
                       oled_test_btn_pressed(PAD_LM));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + BUTTON_WIDTH + 4, left_should_starty, "LJ",
                       oled_test_btn_pressed(PAD_LJ));

    /* Right shoulder */
    int right_should_starty = left_should_starty + BUTTON_HEIGHT + 2;
    oled_test_draw_btn(display, shoulder_startx, right_should_starty, "RS", oled_test_btn_pressed(PAD_RS));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + 2, right_should_starty, "RM",
                       oled_test_btn_pressed(PAD_RM));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + BUTTON_WIDTH + 4, right_should_starty, "RJ",
                       oled_test_btn_pressed(PAD_RJ));

    /* Face buttons */
    oled_test_draw_btn(display, 108, 17, "^", oled_test_btn_pressed(PAD_RB_UP));
    oled_test_draw_btn(display, 108, 39, "X", oled_test_btn_pressed(PAD_RB_DOWN));
    oled_test_draw_btn(display, 94, 28, "[]", oled_test_btn_pressed(PAD_RB_LEFT));
    oled_test_draw_btn(display, 110, 28, "O", oled_test_btn_pressed(PAD_RB_RIGHT));

    /* Center buttons */
    int center_startx = 30;
    oled_test_draw_btn(display, center_startx, 49, "SH", oled_test_btn_pressed(PAD_MS));
    oled_test_draw_btn(display, center_startx + BUTTON_WIDTH + 2, 49, "OP", oled_test_btn_pressed(PAD_MM));
    oled_test_draw_btn(display, center_startx + (BUTTON_WIDTH * 2) + 4, 49, "PS", oled_test_btn_pressed(PAD_MT));
    oled_test_draw_btn(display, center_startx + (BUTTON_WIDTH * 3) + 6, 49, "TP", oled_test_btn_pressed(PAD_MQ));
}

/* --------------------------------------------
 * JOYSTICK TEST
 * -------------------------------------------- */

#define JOYSTICK_RADIUS 15
#define JOYSTICK_DOT_RADIUS 2

static int oled_joystick_scale(int16_t value, int radius)
{
    int result = ((int32_t)value * radius) / 127;
    if (result > radius) result = radius;
    if (result < -radius) result = -radius;
    return result;
}

static void oled_draw_joystick(ssd1306_handle_t display, int cx, int cy, int16_t x, int16_t y, const char* label)
{
    char debug[24];

    /* Joystick boundary */
    ssd1306_draw_circle(display, cx, cy, JOYSTICK_RADIUS, false);

    /* Center reference */
    ssd1306_draw_circle(display, cx, cy, 2, false);

    /* Joystick position */
    int px = cx + oled_joystick_scale(x, JOYSTICK_RADIUS - JOYSTICK_DOT_RADIUS);
    int py = cy + oled_joystick_scale(y, JOYSTICK_RADIUS - JOYSTICK_DOT_RADIUS);

    ssd1306_draw_circle(display, px, py, JOYSTICK_DOT_RADIUS, true);

    /* Label */
    ssd1306_draw_text(display, cx - 10, cy + JOYSTICK_RADIUS + 3, label, true);

    /* Axis values */
    snprintf(debug, sizeof(debug), "%d,%d", x, y);
    ssd1306_draw_text(display, cx - 20, cy - JOYSTICK_RADIUS - 9, debug, true);
}

void oled_draw_joystick_test_screen(ssd1306_handle_t display)
{
    if (display == NULL) return;

    if (ctrl_input == NULL)
    {
        ssd1306_draw_text(display, 25, 30, "NO INPUT", true);
        return;
    }

    /* Left joystick */
    oled_draw_joystick(
        display,
        34, 28,
        ctrl_input->axes[AXIS_LX].value,
        ctrl_input->axes[AXIS_LY].value,
        "LEFT"
    );

    /* Right joystick */
    oled_draw_joystick(
        display,
        74, 28,
        ctrl_input->axes[AXIS_RX].value,
        ctrl_input->axes[AXIS_RY].value,
        "RIGHT"
    );
}

/* --------------------------------------------
 * RUMBLE TEST SCREEN
 * -------------------------------------------- */

void oled_draw_rumble_test_screen(ssd1306_handle_t display)
{
    static bool previous_pressed = false;

    if (display == NULL) return;

    if (ctrl_input == NULL)
    {
        ssd1306_draw_text(display, 25, 30, "NO INPUT", true);
        previous_pressed = false;
        return;
    }

    bool up_pressed = oled_test_btn_pressed(PAD_LD_UP);
    bool down_pressed = oled_test_btn_pressed(PAD_LD_DOWN);

    if (up_pressed && !previous_pressed)
    {
        adapter_toggle_fb(0, 150000, 255, 0);
    }
    else if (down_pressed && !previous_pressed)
    {
        adapter_toggle_fb(0, 150000, 0, 255);
    }

    previous_pressed = up_pressed || down_pressed;

    ssd1306_draw_text(display, 30, 3, "RUMBLE TEST", true);
    oled_test_draw_btn(display, 44, 23, "^", up_pressed);
    oled_test_draw_btn(display, 44 + BUTTON_WIDTH + 2, 23, "v", down_pressed);
    ssd1306_draw_text(display, 15, 49, "PRESS TO VIBRATE", true);
}

/* --------------------------------------------
 * LOW BATTERY SOUND TEST SCREEN
 * -------------------------------------------- */

void oled_draw_lbat_test_screen(ssd1306_handle_t display)
{
    static bool previous_pressed = false;

    if (display == NULL) return;

    if (ctrl_input == NULL)
    {
        ssd1306_draw_text(display, 25, 30, "NO INPUT", true);
        previous_pressed = false;
        return;
    }

    bool up_pressed = oled_test_btn_pressed(PAD_LD_UP);
    if (up_pressed && !previous_pressed)
    {
        buzzer_play(BUZZER_SONG_BATTERY_LOW);
    }

    previous_pressed = up_pressed;

    oled_test_draw_btn(display, 44, 23, "^", up_pressed);
    ssd1306_draw_text(display, 15, 49, "PRESS TO PLAY", true);
}

/* --------------------------------------------
 * LOW BATTERY SOUND TEST SCREEN
 * -------------------------------------------- */

void oled_draw_pair_screen(ssd1306_handle_t display)
{
    if (display == NULL) return;

    static int64_t timer = 0;
    static const uint8_t *icons[] = {
        oled_icon_loading_0_8,
        oled_icon_loading_1_8,
        oled_icon_loading_2_8,
        oled_icon_loading_3_8,
    };
    static uint8_t index = 0;

    int64_t now = esp_timer_get_time();
    if (now - timer >= 200000)
    {
        index = (index + 1) % 4;
        timer = now;
    }

    const uint8_t *icon = icons[index];
    oled_draw_icon(display, 40, 20, oled_icon_bt_8, true, 2);
    oled_draw_icon(display, 40 + (OLED_ICON_WIDTH*2) + 5, 20, icon, true, 2);
    ssd1306_draw_text(display, 40, 49, OLED_PAIRING, true);
}
